#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Application/Application.h"
#include "o2/Events/ApplicationEventsListener.h"
#include "o2/Utils/Math/Vector2.h"
#include "o2/Utils/Types/String.h"

using namespace o2;

// Window-size / content-size queries live in o2RenderTests' ApplicationWindowTest.cpp
// because they require a real window — they're not meaningful in the headless tier.

TEST(Application, IsCursorInfiniteModeDefaultsToFalse) {
    EXPECT_FALSE(o2Application.IsCursorInfiniteModeOn());
}

TEST(Application, SetCursorInfiniteModeTogglesFlag) {
    bool original = o2Application.IsCursorInfiniteModeOn();
    o2Application.SetCursorInfiniteMode(true);
    EXPECT_TRUE(o2Application.IsCursorInfiniteModeOn());
    o2Application.SetCursorInfiniteMode(false);
    EXPECT_FALSE(o2Application.IsCursorInfiniteModeOn());
    o2Application.SetCursorInfiniteMode(original);
}

TEST(Application, GetGraphicsScaleIsPositive) {
    EXPECT_GT(o2Application.GetGraphicsScale(), 0.0f);
}

TEST(Application, GetBinPathReturnsNonEmptyPath) {
    EXPECT_FALSE(o2Application.GetBinPath().IsEmpty());
}

TEST(Application, GetScreenResolutionReturnsPositiveDimensions) {
    Vec2I res = o2Application.GetScreenResolution();
    EXPECT_GT(res.x, 0);
    EXPECT_GT(res.y, 0);
}

TEST(Application, CallbackFunctionsHoldUserClosures) {
    int activated = 0;
    auto savedActivated = o2Application.onActivated;
    o2Application.onActivated = [&] { activated++; };

    o2Application.onActivated();
    o2Application.onActivated();
    EXPECT_EQ(activated, 2);

    o2Application.onActivated = savedActivated;
}

namespace
{
    class CountingApplicationListener: public RefCounterable, public ApplicationEventsListener
    {
    public:
        int activated = 0, deactivated = 0;

        RefCounter* GetRefCounter() const override { return RefCounterable::GetRefCounter(); }

        void OnApplicationActivated() override { activated++; }
        void OnApplicationDeactivated() override { deactivated++; }
    };
}

TEST(Application, SetActiveNotifiesOncePerChange) {
    int activated = 0, deactivated = 0;
    auto savedActivated = o2Application.onActivated;
    auto savedDeactivated = o2Application.onDeactivated;
    o2Application.onActivated = [&] { activated++; };
    o2Application.onDeactivated = [&] { deactivated++; };
    auto listener = mmake<CountingApplicationListener>();

    EXPECT_TRUE(o2Application.IsActive());
    o2Application.SetActive(true);
    o2Application.SetActive(false);
    o2Application.SetActive(false);
    EXPECT_FALSE(o2Application.IsActive());
    o2Application.SetActive(true);
    o2Application.SetActive(true);

    EXPECT_TRUE(o2Application.IsActive());
    EXPECT_EQ(deactivated, 1);
    EXPECT_EQ(activated, 1);
    EXPECT_EQ(listener->deactivated, 1);
    EXPECT_EQ(listener->activated, 1);

    o2Application.onActivated = savedActivated;
    o2Application.onDeactivated = savedDeactivated;
}
