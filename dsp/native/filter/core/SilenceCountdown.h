#pragma once

namespace skelly::philter::detail {
// Keep the final active oversampling block even when its length exceeds the
// remaining countdown. Once idle, hold at zero indefinitely (no signed wrap).
// Precondition: frames > 0, resetFrames >= 0, remaining >= 0.
inline bool advanceSilenceCountdown(int& remaining, int resetFrames, int frames, bool silent) noexcept
{
    const bool active = !silent || remaining > 0;
    remaining = !silent ? resetFrames : (remaining > frames ? remaining - frames : 0);
    return active;
}
}
