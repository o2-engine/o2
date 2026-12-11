#pragma once

#include "o2/Utils/Basic/IObject.h"
#include "o2/Utils/Types/Containers/Vector.h"
#include "o2/Utils/Types/String.h"

namespace o2
{
    // The standard taps of a phone: a selection tick, impacts of three strengths, notifications of an outcome
    enum class HapticFeedback { Selection, Light, Medium, Heavy, Success, Warning, Error };

    // -------------------------------------------------------------------------------------------
    // The haptic engine of the device, also exposed to scripts as o2.Haptics. iOS plays the UIKit
    // feedbacks and Core Haptics, Android the Vibrator (needs android.permission.VIBRATE and the
    // activity given by AndroidPlatform::SetActivity), the web navigator.vibrate; the desktops have
    // none and the calls do nothing. Call from the main thread
    // -------------------------------------------------------------------------------------------
    class Haptics: public IObject
    {
    public:
        // Returns true when the device can play haptics @SCRIPTABLE
        static bool IsSupported();

        // Plays a standard tap
        static void Play(HapticFeedback feedback);

        // Plays a standard tap by its name: "selection" (or "tap"), "light", "medium", "heavy", "success", "warning",
        // "error"; returns false for an unknown name @SCRIPTABLE
        static bool PlayNamed(const String& name);

        // A knock of the given intensity and sharpness 0..1; with a duration in seconds it rumbles on and dies away over
        // it @SCRIPTABLE
        static void Pulse(float intensity, float sharpness, float duration);

        IOBJECT(Haptics);
    };

    // A vibration as segments: milliseconds of every one and its strength 0..255, 0 is a pause
    struct HapticWave
    {
        Vector<int> timings;
        Vector<int> amplitudes;
    };

    // Returns the tap of the name, false for an unknown one
    bool ParseHapticFeedback(const String& name, HapticFeedback& feedback);

    // Returns the vibration a pulse is played as where there is only a motor (Android, the web); without amplitude
    // control a segment is either off or full, so the rumble keeps only its strong start
    HapticWave MakeHapticPulseWave(float intensity, float sharpness, float duration, bool amplitudeControl);

    // Returns the vibration a tap is played as where the system has no effect of its own for it
    HapticWave MakeHapticFeedbackWave(HapticFeedback feedback, bool amplitudeControl);

    // The platform's part of Haptics, one implementation a platform
    namespace HapticsPlatform
    {
        bool IsSupported();
        void Play(HapticFeedback feedback);
        void Pulse(float intensity, float sharpness, float duration);
    }
}
// --- META ---

PRE_ENUM_META(o2::HapticFeedback);

CLASS_BASES_META(o2::Haptics)
{
    BASE_CLASS(o2::IObject);
}
END_META;
CLASS_FIELDS_META(o2::Haptics)
{
}
END_META;
CLASS_METHODS_META(o2::Haptics)
{

    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE_STATIC(bool, IsSupported);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(void, Play, HapticFeedback);
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE_STATIC(bool, PlayNamed, const String&);
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE_STATIC(void, Pulse, float, float, float);
}
END_META;
// --- END META ---
