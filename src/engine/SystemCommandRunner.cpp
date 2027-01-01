#include "synombie/engine/SystemCommandRunner.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <chrono>
#include <cstddef>

#if ! JUCE_WINDOWS
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#if JUCE_MAC
#include <crt_externs.h>
#endif
#endif

namespace synombie::engine
{

namespace
{
constexpr std::size_t mostOutput = 64 * 1024; // the rest is read and dropped
constexpr int lookEveryMs = 50;

juce::String readable (const std::string& text)
{
    return juce::String::fromUTF8 (text.c_str());
}

bool canRun (const juce::File& file)
{
#if JUCE_WINDOWS
    return file.existsAsFile();
#else
    return file.existsAsFile() && access (file.getFullPathName().toRawUTF8(), X_OK) == 0;
#endif
}

/** The program at this path, where "*" stands for any one folder: the one changed last that has it. */
juce::File programAt (const juce::String& path)
{
    const auto star = path.indexOf ("/*/");
    if (star < 0)
        return canRun (juce::File (path)) ? juce::File (path) : juce::File();

    auto folders = juce::File (path.substring (0, star)).findChildFiles (juce::File::findDirectories, false);
    std::sort (folders.begin(), folders.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getLastModificationTime() > b.getLastModificationTime(); });
    for (const auto& folder : folders)
        if (const auto found = programAt (folder.getFullPathName() + path.substring (star + 2)); found != juce::File())
            return found;
    return {};
}

using Clock = std::chrono::steady_clock;

#if JUCE_WINDOWS
ICommandRunner::Result runHere (const Command& command, Clock::time_point until, const std::atomic<bool>& stop)
{
    juce::StringArray arguments;
    for (const auto& one : command)
        arguments.add (readable (one));

    juce::ChildProcess process;
    ICommandRunner::Result result;
    result.started = process.start (arguments, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr);
    if (! result.started)
        return result;
    while (! process.waitForProcessToFinish (lookEveryMs))
        if (stop || Clock::now() >= until)
        {
            result.timedOut = true;
            process.kill();
            return result;
        }
    result.exitCode = static_cast<int> (process.getExitCode());
    result.output = process.readAllProcessOutput().toStdString().substr (0, mostOutput); // it has ended: never waits
    return result;
}
#else
/** Reads what is there, without waiting for more. */
void readInto (std::string& output, int pipe)
{
    char buffer[4096];
    for (;;)
    {
        const auto count = read (pipe, buffer, sizeof (buffer));
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return;
        output.append (buffer, std::min (static_cast<std::size_t> (count), mostOutput - output.size()));
    }
}

ICommandRunner::Result runHere (const Command& command, Clock::time_point until, const std::atomic<bool>& stop)
{
    ICommandRunner::Result result;
    int ends[2] {};
    if (pipe (ends) != 0)
        return result;
    for (const auto end : ends)
        fcntl (end, F_SETFD, FD_CLOEXEC);
    fcntl (ends[0], F_SETFL, O_NONBLOCK);

    std::vector<char*> arguments;
    for (const auto& one : command)
        arguments.push_back (const_cast<char*> (one.c_str())); // POSIX takes them so, and does not change them
    arguments.push_back (nullptr);

    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init (&files);
    posix_spawn_file_actions_addopen (&files, STDIN_FILENO, "/dev/null", O_RDONLY, 0); // it can ask nothing
    posix_spawn_file_actions_adddup2 (&files, ends[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2 (&files, ends[1], STDERR_FILENO);
    posix_spawnattr_t how;
    posix_spawnattr_init (&how);
    short flags = POSIX_SPAWN_SETPGROUP; // a group of its own, so that what it starts ends with it
#if JUCE_MAC
    flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;        // none of the host's files or sockets
    char** const environment = *_NSGetEnviron(); // a plugin has no `environ` of its own
#else
    char** const environment = environ;
#endif
    posix_spawnattr_setflags (&how, flags);

    pid_t child = 0;
    result.started = posix_spawn (&child, command.front().c_str(), &files, &how, arguments.data(), environment) == 0;
    posix_spawnattr_destroy (&how);
    posix_spawn_file_actions_destroy (&files);
    close (ends[1]);

    if (result.started)
    {
        int state = 0;
        for (;;)
        {
            const auto ended = waitpid (child, &state, WNOHANG);
            readInto (result.output, ends[0]);
            if (ended == child)
            {
                result.exitCode = WIFEXITED (state) ? WEXITSTATUS (state) : -1;
                break;
            }
            if (ended < 0 && errno != EINTR) // the host collects every child itself: how it ended is not known
                break;
            if (stop || Clock::now() >= until)
            {
                result.timedOut = true;
                kill (-child, SIGTERM); // it may be writing the user's settings: let it finish that
                const auto patience = Clock::now() + std::chrono::milliseconds (300);
                pid_t gone = 0;
                while ((gone = waitpid (child, &state, WNOHANG)) == 0 && Clock::now() < patience)
                    juce::Thread::sleep (5);
                kill (-child, SIGKILL); // and whatever it started
                if (gone == child)
                    break;
                while (waitpid (child, &state, 0) < 0 && errno == EINTR)
                {
                }
                break;
            }
            pollfd waiting { ends[0], POLLIN, 0 };
            poll (&waiting, 1, lookEveryMs);
            if ((waiting.revents & POLLHUP) != 0) // it closed its output but runs on: poll() would not wait
                juce::Thread::sleep (5);
        }
    }
    close (ends[0]);
    return result;
}
#endif
} // namespace

std::string SystemCommandRunner::find (const std::vector<std::string>& programs)
{
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
    for (const auto& one : programs)
    {
        auto path = readable (one);
        if (path.startsWith ("~/"))
            path = home + path.substring (1);
        if (const auto found = programAt (path); found != juce::File())
            return found.getFullPathName().toStdString();
    }
    return {};
}

ICommandRunner::Result SystemCommandRunner::run (const Command& command, int timeoutMs, const std::atomic<bool>& stop)
{
    if (command.empty() || ! canRun (juce::File (readable (command.front()))))
        return {};
    return runHere (command, Clock::now() + std::chrono::milliseconds (timeoutMs), stop);
}

} // namespace synombie::engine
