#include "o2/stdafx.h"
#include "o2/Application/Application.h"
#include "o2/Events/EventSystem.h"

namespace o2
{
    DECLARE_SINGLETON(Application);

    Application::Application(RefCounter* refCounter):
        Integration(refCounter)
    {}

    Application::~Application()
    {}

    void Application::OnResized(const Vec2I& size)
    {
        mWindowedSize = size;

		Integration::OnResized(size);

        if (mReady)
        {
            onResizing.Invoke();
            OnResizing();
        }
    }

    void Application::OnResized(const Vec2I& size, float graphicsScale)
    {
        if (graphicsScale > 0.0f)
            mGraphicsScale = graphicsScale;

        OnResized(size);
    }

    void Application::ProcessFrame()
    {
        if (!mReady)
			return;

		if (mCursorInfiniteModeEnabled)
			CheckCursorInfiniteMode();

		Integration::ProcessFrame();
    }

    void Application::SetCursorInfiniteMode(bool enabled)
    {
        mCursorInfiniteModeEnabled = enabled;
    }

    bool Application::IsCursorInfiniteModeOn() const
    {
        return mCursorInfiniteModeEnabled;
    }
    
    float Application::GetGraphicsScale() const
    {
        return mGraphicsScale;
    }

    void Application::SetActive(bool active)
    {
        if (mIsActive == active)
            return;

        mIsActive = active;
        if (active)
        {
            OnActivated();
            onActivated.Invoke();
            if (EventSystem::IsSingletonInitialzed())
                o2Events.OnApplicationActivated();
        }
        else
        {
            OnDeactivated();
            onDeactivated.Invoke();
            if (EventSystem::IsSingletonInitialzed())
                o2Events.OnApplicationDeactivated();
        }
    }

    bool Application::IsActive() const
    {
        return mIsActive;
    }

    void Application::SetWindowSize(const Vec2I& size)
    {
        SetWindowSizePlatform(size);
        OnResized(size);
	}
}
// --- META ---

DECLARE_CLASS(o2::Application, o2__Application);
// --- END META ---
