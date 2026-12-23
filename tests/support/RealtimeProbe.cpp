// A function marked as the audio path is, that allocates: RealtimeSanitizer must stop it (R91).
#include "synombie/dsp/RealTime.h"

#include <cstdlib>

namespace
{
void process() noexcept SYNOMBIE_NONBLOCKING
{
    void* volatile p = std::malloc (64); // volatile: an unused allocation may be optimised away
    std::free (p);
}
} // namespace

int main()
{
    process();
    return 0;
}
