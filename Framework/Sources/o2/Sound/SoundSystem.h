#pragma once

#include <atomic>

#include "o2/Utils/Math/Vector3.h"
#include "o2/Utils/Singleton.h"
#include "o2/Utils/Types/Containers/Vector.h"
#include "o2/Utils/Types/Ref.h"

// Sound system access macros
#define o2Sounds o2::SoundSystem::Instance()

struct ma_context;
struct ma_engine;

namespace o2
{
    FORWARD_CLASS_REF(LogStream);

    class SoundListener;
    class SoundPlayer;

    // ---------------------------------------------------------------------------------
    // Sound system. Manages audio device, mixing and spatial listener placed at camera
    // ---------------------------------------------------------------------------------
    class SoundSystem : public Singleton<SoundSystem>
    {
    public:
        // Default constructor. Initializes audio engine, in headless mode uses null backend
        SoundSystem(RefCounter* refCounter);

        // Destructor. Releases all players backends and audio engine
        ~SoundSystem();

        // Updates listener from current render camera and players scrub state
        void Update(float dt);

        // Forces the null audio backend: the whole sound API keeps working, but no audio device is
        // opened and nothing reaches the speakers. Must be set before the sound system is created,
        // so before Application::Initialize. Non-headless test runners use it to stay quiet
        static void SetSilent(bool silent);

        // Returns true when the null audio backend is forced
        static bool IsSilent();

        // Sets master volume
        void SetVolume(float volume);

        // Returns master volume
        float GetVolume() const;

        // Sets spatial listener position
        void SetListenerPosition(const Vec3F& position);

        // Returns spatial listener position
        Vec3F GetListenerPosition() const;

        // Sets spatial listener orientation
        void SetListenerOrientation(const Vec3F& forward, const Vec3F& up);

        // Registers sound player for scrub playback tracking
        void RegisterPlayer(SoundPlayer* player);

        // Unregisters sound player
        void UnregisterPlayer(SoundPlayer* player);

        // Registers listener object; the first listening one drives the listener point
        void RegisterListener(SoundListener* listener);

        // Unregisters listener object
        void UnregisterListener(SoundListener* listener);

        // Returns listener object driving the listener point, null when camera is used
        Ref<SoundListener> GetActiveListener() const;

        // Stops the audio device while the application is out of sight (Android onPause): nothing is mixed or heard, the
        // sounds go on from where they were when it starts again. May be called from any thread
        void SetSuspended(bool suspended);

        // Returns true while the audio device is stopped by SetSuspended
        bool IsSuspended() const;

        // Returns true if audio engine initialized successfully
        bool IsReady() const;

        // Returns backend audio engine
        ma_engine* GetEngine() const;

    protected:
        Ref<LogStream> mLog; // Sound log stream

        ma_context* mContext = nullptr; // Backend context, created for null backend fallback
        ma_engine*  mEngine = nullptr;  // Backend audio engine

        bool mReady = false; // True if audio engine initialized successfully

        float mVolume = 1.0f; // Master volume

        std::atomic<bool> mSuspended = false; // The device is stopped by SetSuspended

        static bool sSilent; // Force the null backend, see SetSilent

        Vector<WeakRef<SoundPlayer>>   mPlayers;   // All registered sound players
        Vector<WeakRef<SoundListener>> mListeners; // All registered listener objects

    protected:
        // Places listener at current render camera
        void UpdateListenerFromCamera();
    };
}
