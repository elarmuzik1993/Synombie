#pragma once

/** Marks a function the audio thread enters (AUDIO-THREAD.md R91): `void process() noexcept
    SYNOMBIE_NONBLOCKING;`, before any `override`. Built with RealtimeSanitizer (the `rtsan` preset), a
    lock, a system call or any malloc or free reached from it stops the program. Every other build,
    whose compiler may not know the attribute, sees nothing. */
#if defined(__has_feature)
#if __has_feature(realtime_sanitizer)
#define SYNOMBIE_NONBLOCKING [[clang::nonblocking]]
#endif
#endif
#ifndef SYNOMBIE_NONBLOCKING
#define SYNOMBIE_NONBLOCKING
#endif
