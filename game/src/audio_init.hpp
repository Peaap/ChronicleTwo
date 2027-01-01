#pragma once

namespace audio { struct PlaybackDriver; }
union SDL_Event;
void AudioDeviceEvent(const SDL_Event &event);

// False only when a device was requested and could not be opened. True when output runs, when a WAV
// capture is open, or when <prefix>_AUDIO=off.
// Headless runs advance the full mixer from logic ticks without a playback device.
bool AudioInit(bool headless = false, const audio::PlaybackDriver *driver = nullptr);

// True when the full mixer is driven by logic ticks.
bool AudioUsesTickClock();
// Also covers intentional pauses and device failures before the next pump.
bool AudioOwnsStreamClock();

void AudioShutdown();
