#include "o2/stdafx.h"

#ifdef PLATFORM_ANDROID

#include <jni.h>

#include "o2/Application/Android/AndroidPlatform.h"
#include "o2/Application/Haptics.h"

namespace o2
{
    namespace
    {
        // The system's own effects (VibrationEffect.EFFECT_*), Android 10 and up
        const int effectClick = 0, effectTick = 2, effectHeavyClick = 5;

        struct Vibrator
        {
            bool    looked = false;
            jobject vibrator = nullptr; // Global reference to android.os.Vibrator, null without one
            int     sdk = 0;
            bool    amplitudeControl = false;
        };

        Vibrator vibrator;

        JNIEnv* Env()
        {
            JavaVM* jvm = AndroidPlatform::GetJVM();
            if (!jvm)
                return nullptr;

            JNIEnv* env = nullptr;
            if (jvm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK && jvm->AttachCurrentThread(&env, nullptr) != JNI_OK)
                return nullptr;

            return env;
        }

        // A Java exception of a call is dropped: a vibration that fails is not worth more than nothing felt
        bool Failed(JNIEnv* env)
        {
            if (!env->ExceptionCheck())
                return false;

            env->ExceptionClear();
            return true;
        }

        Vibrator& Get(JNIEnv* env)
        {
            if (vibrator.looked || !env)
                return vibrator;

            vibrator.looked = true;

            jclass version = env->FindClass("android/os/Build$VERSION");
            vibrator.sdk = env->GetStaticIntField(version, env->GetStaticFieldID(version, "SDK_INT", "I"));
            env->DeleteLocalRef(version);

            jobject context = AndroidPlatform::GetActivity();
            if (!context || Failed(env))
                return vibrator;

            jclass contextClass = env->GetObjectClass(context);
            jmethodID getService = env->GetMethodID(contextClass, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
            jstring name = env->NewStringUTF("vibrator");
            jobject service = env->CallObjectMethod(context, getService, name);
            env->DeleteLocalRef(name);
            env->DeleteLocalRef(contextClass);
            if (Failed(env) || !service)
                return vibrator;

            jclass vibratorClass = env->FindClass("android/os/Vibrator");
            bool present = env->CallBooleanMethod(service, env->GetMethodID(vibratorClass, "hasVibrator", "()Z"));
            if (!Failed(env) && present)
            {
                if (vibrator.sdk >= 26)
                {
                    vibrator.amplitudeControl = env->CallBooleanMethod(service, env->GetMethodID(vibratorClass, "hasAmplitudeControl", "()Z"));
                    if (Failed(env))
                        vibrator.amplitudeControl = false;
                }

                vibrator.vibrator = env->NewGlobalRef(service);
            }

            env->DeleteLocalRef(vibratorClass);
            env->DeleteLocalRef(service);
            return vibrator;
        }

        void Vibrate(JNIEnv* env, jobject effect)
        {
            if (!effect)
                return;

            jclass vibratorClass = env->FindClass("android/os/Vibrator");
            jmethodID vibrate = env->GetMethodID(vibratorClass, "vibrate", "(Landroid/os/VibrationEffect;)V");
            env->CallVoidMethod(vibrator.vibrator, vibrate, effect);
            Failed(env);
            env->DeleteLocalRef(vibratorClass);
        }

        void PlayWave(const HapticWave& wave)
        {
            JNIEnv* env = Env();
            if (!env || !Get(env).vibrator || wave.timings.IsEmpty())
                return;

            int count = wave.timings.Count();
            jlongArray timings = env->NewLongArray(count);
            Vector<jlong> times;
            for (int time : wave.timings)
                times.Add(time);

            env->SetLongArrayRegion(timings, 0, count, times.Data());

            if (vibrator.sdk >= 26)
            {
                jintArray amplitudes = env->NewIntArray(count);
                env->SetIntArrayRegion(amplitudes, 0, count, (const jint*)wave.amplitudes.Data());

                jclass effectClass = env->FindClass("android/os/VibrationEffect");
                jmethodID createWaveform = env->GetStaticMethodID(effectClass, "createWaveform", "([J[II)Landroid/os/VibrationEffect;");
                jobject effect = env->CallStaticObjectMethod(effectClass, createWaveform, timings, amplitudes, -1);
                if (!Failed(env))
                    Vibrate(env, effect);

                if (effect)
                    env->DeleteLocalRef(effect);

                env->DeleteLocalRef(effectClass);
                env->DeleteLocalRef(amplitudes);
            }
            else
            {
                // Before Android 8 a pattern starts with a pause and goes on by turns: the strengths are lost
                Vector<jlong> pattern = { 0 };
                for (int i = 0; i < count; i++)
                {
                    bool on = wave.amplitudes[i] > 0;
                    if ((pattern.Count() % 2 == 1) == on)
                        pattern.Add(wave.timings[i]);
                    else
                        pattern.Last() += wave.timings[i];
                }

                jlongArray onOff = env->NewLongArray(pattern.Count());
                env->SetLongArrayRegion(onOff, 0, pattern.Count(), pattern.Data());

                jclass vibratorClass = env->FindClass("android/os/Vibrator");
                env->CallVoidMethod(vibrator.vibrator, env->GetMethodID(vibratorClass, "vibrate", "([JI)V"), onOff, -1);
                Failed(env);
                env->DeleteLocalRef(vibratorClass);
                env->DeleteLocalRef(onOff);
            }

            env->DeleteLocalRef(timings);
        }

        bool PlayEffect(int id)
        {
            JNIEnv* env = Env();
            if (!env || !Get(env).vibrator || vibrator.sdk < 29)
                return false;

            jclass effectClass = env->FindClass("android/os/VibrationEffect");
            jmethodID createPredefined = env->GetStaticMethodID(effectClass, "createPredefined", "(I)Landroid/os/VibrationEffect;");
            jobject effect = env->CallStaticObjectMethod(effectClass, createPredefined, id);
            bool played = !Failed(env) && effect;
            if (played)
                Vibrate(env, effect);

            if (effect)
                env->DeleteLocalRef(effect);

            env->DeleteLocalRef(effectClass);
            return played;
        }
    }

    namespace HapticsPlatform
    {
        bool IsSupported()
        {
            return Get(Env()).vibrator != nullptr;
        }

        void Play(HapticFeedback feedback)
        {
            // The light taps are the system's own: tuned to the motor of the phone
            int effect = feedback == HapticFeedback::Selection ? effectTick :
                         feedback == HapticFeedback::Light ? effectClick :
                         feedback == HapticFeedback::Medium ? effectHeavyClick : -1;

            if (effect >= 0 && PlayEffect(effect))
                return;

            JNIEnv* env = Env();
            PlayWave(MakeHapticFeedbackWave(feedback, Get(env).amplitudeControl));
        }

        void Pulse(float intensity, float sharpness, float duration)
        {
            JNIEnv* env = Env();
            PlayWave(MakeHapticPulseWave(intensity, sharpness, duration, Get(env).amplitudeControl));
        }
    }
}

#endif
