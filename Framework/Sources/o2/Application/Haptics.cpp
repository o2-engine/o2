#include "o2/stdafx.h"
#include "Haptics.h"

#include "o2/Utils/Math/Math.h"

#include <cmath>

#if defined(PLATFORM_WASM)
#include <emscripten.h>
#endif

namespace o2
{
    bool Haptics::IsSupported()
    {
        return HapticsPlatform::IsSupported();
    }

    void Haptics::Play(HapticFeedback feedback)
    {
        HapticsPlatform::Play(feedback);
    }

    bool Haptics::PlayNamed(const String& name)
    {
        HapticFeedback feedback;
        if (!ParseHapticFeedback(name, feedback))
            return false;

        Play(feedback);
        return true;
    }

    void Haptics::Pulse(float intensity, float sharpness, float duration)
    {
        if (intensity <= 0.0f)
            return;

        HapticsPlatform::Pulse(Math::Clamp01(intensity), Math::Clamp01(sharpness), Math::Max(duration, 0.0f));
    }

    bool ParseHapticFeedback(const String& name, HapticFeedback& feedback)
    {
        static const struct { const char* name; HapticFeedback feedback; } names[] = {
            { "selection", HapticFeedback::Selection }, { "tap", HapticFeedback::Selection },
            { "light", HapticFeedback::Light }, { "medium", HapticFeedback::Medium }, { "heavy", HapticFeedback::Heavy },
            { "success", HapticFeedback::Success }, { "warning", HapticFeedback::Warning }, { "error", HapticFeedback::Error } };

        for (auto& entry : names)
        {
            if (name == entry.name)
            {
                feedback = entry.feedback;
                return true;
            }
        }

        return false;
    }

    namespace
    {
        // A segment joins the previous one of the same strength: a motor without amplitude control gets fewer switches
        void AddSegment(HapticWave& wave, int milliseconds, int amplitude)
        {
            if (milliseconds <= 0)
                return;

            if (!wave.amplitudes.IsEmpty() && wave.amplitudes.Last() == amplitude)
                wave.timings.Last() += milliseconds;
            else
            {
                wave.timings.Add(milliseconds);
                wave.amplitudes.Add(amplitude);
            }
        }

        int Amplitude(float strength)
        {
            return Math::Clamp((int)std::lround(strength*255.0f), 0, 255);
        }

        // A knock: without amplitude control a weak one is felt by being shorter
        void AddKnock(HapticWave& wave, float milliseconds, float strength, bool amplitudeControl)
        {
            if (amplitudeControl)
                AddSegment(wave, (int)std::lround(milliseconds), Math::Max(Amplitude(strength), 1));
            else
                AddSegment(wave, (int)std::lround(milliseconds*Math::Lerp(0.4f, 1.0f, strength)), 255);
        }
    }

    HapticWave MakeHapticPulseWave(float intensity, float sharpness, float duration, bool amplitudeControl)
    {
        HapticWave wave;
        intensity = Math::Clamp01(intensity);
        sharpness = Math::Clamp01(sharpness);
        if (intensity <= 0.0f)
            return wave;

        // A sharp knock is short, a soft one lasts longer
        AddKnock(wave, Math::Lerp(30.0f, 12.0f, sharpness), intensity, amplitudeControl);

        if (duration <= 0.02f)
            return wave;

        // The rumble dies away as on Core Haptics: full at once, a third at the middle, nothing at the end
        int total = (int)std::lround(duration*1000.0f);
        int segments = Math::Clamp((total + 24)/25, 2, 16);
        for (int i = 0; i < segments; i++)
        {
            int start = total*i/segments, end = total*(i + 1)/segments;
            float middle = (float)(start + end)*0.5f/(float)total;
            float curve = middle < 0.5f ? Math::Lerp(1.0f, 0.35f, middle*2.0f) : Math::Lerp(0.35f, 0.0f, (middle - 0.5f)*2.0f);

            int amplitude = amplitudeControl ? Amplitude(intensity*0.85f*curve) : (curve >= 0.5f ? 255 : 0);
            if (amplitude <= 0)
                break;

            AddSegment(wave, end - start, amplitude);
        }

        return wave;
    }

    HapticWave MakeHapticFeedbackWave(HapticFeedback feedback, bool amplitudeControl)
    {
        HapticWave wave;
        switch (feedback)
        {
        case HapticFeedback::Selection: AddKnock(wave, 8.0f, 0.35f, amplitudeControl); break;
        case HapticFeedback::Light:     AddKnock(wave, 12.0f, 0.5f, amplitudeControl); break;
        case HapticFeedback::Medium:    AddKnock(wave, 16.0f, 0.75f, amplitudeControl); break;
        case HapticFeedback::Heavy:     AddKnock(wave, 24.0f, 1.0f, amplitudeControl); break;

        case HapticFeedback::Success:
            AddKnock(wave, 14.0f, 0.55f, amplitudeControl);
            AddSegment(wave, 70, 0);
            AddKnock(wave, 18.0f, 1.0f, amplitudeControl);
            break;

        case HapticFeedback::Warning:
            AddKnock(wave, 18.0f, 1.0f, amplitudeControl);
            AddSegment(wave, 90, 0);
            AddKnock(wave, 14.0f, 0.55f, amplitudeControl);
            break;

        case HapticFeedback::Error:
            for (int i = 0; i < 3; i++)
            {
                if (i > 0)
                    AddSegment(wave, 60, 0);

                AddKnock(wave, 16.0f, 0.9f, amplitudeControl);
            }
            break;
        }

        return wave;
    }
}

#if defined(PLATFORM_WASM)

EM_JS(int, O2HapticsCanVibrate, (), {
    return typeof navigator !== "undefined" && typeof navigator.vibrate === "function" ? 1 : 0;
});

EM_JS(void, O2HapticsVibrate, (const int* pattern, int count), {
    if (typeof navigator === "undefined" || typeof navigator.vibrate !== "function")
        return;

    var list = [];
    for (var i = 0; i < count; i++)
        list.push(HEAP32[(pattern >> 2) + i]);

    navigator.vibrate(list);
});

namespace o2
{
    namespace HapticsPlatform
    {
        // navigator.vibrate takes the on and off times by turns, starting with on
        void Vibrate(const HapticWave& wave)
        {
            Vector<int> pattern;
            for (int i = 0; i < wave.timings.Count(); i++)
            {
                bool on = wave.amplitudes[i] > 0;
                if ((pattern.Count() % 2 == 0) == on)
                    pattern.Add(wave.timings[i]);
                else if (!pattern.IsEmpty())
                    pattern.Last() += wave.timings[i];
            }

            if (!pattern.IsEmpty())
                O2HapticsVibrate(pattern.Data(), pattern.Count());
        }

        bool IsSupported()
        {
            return O2HapticsCanVibrate() != 0;
        }

        void Play(HapticFeedback feedback)
        {
            Vibrate(MakeHapticFeedbackWave(feedback, false));
        }

        void Pulse(float intensity, float sharpness, float duration)
        {
            Vibrate(MakeHapticPulseWave(intensity, sharpness, duration, false));
        }
    }
}

#elif !defined(PLATFORM_ANDROID) && !defined(PLATFORM_IOS)

namespace o2
{
    namespace HapticsPlatform
    {
        bool IsSupported()
        {
            return false;
        }

        void Play(HapticFeedback feedback)
        {}

        void Pulse(float intensity, float sharpness, float duration)
        {}
    }
}

#endif
// --- META ---

ENUM_META(o2::HapticFeedback, o2__HapticFeedback)
{
    ENUM_ENTRY(Error);
    ENUM_ENTRY(Heavy);
    ENUM_ENTRY(Light);
    ENUM_ENTRY(Medium);
    ENUM_ENTRY(Selection);
    ENUM_ENTRY(Success);
    ENUM_ENTRY(Warning);
}
END_ENUM_META;

DECLARE_CLASS(o2::Haptics, o2__Haptics);
// --- END META ---
