#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Utils/Math/Math.h"
#include "o2/Utils/Math/Matrix4.h"
#include "o2/Utils/Math/Quaternion.h"

using namespace o2;

namespace
{
    const float rotationTolerance = 1e-6f;
    const float gimbalLockTolerance = 2e-6f;
}

// FromEuler(ToEuler(q)) must reproduce the rotation at the gimbal lock (pitch +-90),
// where the naive conversion collapses roll and yaw and corrupts the orientation
TEST(QuatEuler, RoundTripAtGimbalLock)
{
    // Rotation composed over a yaw-90 orientation, like ring drags on upright Z-up objects
    Quat current = Quat::FromEuler(Vec3F(0.0f, Math::Deg2rad(90.0f), 0.5f));
    Quat rotated = Quat::FromAxisAngle(current*Vec3F(1, 0, 0), 0.35f)*current;

    Quat back = Quat::FromEuler(rotated.ToEuler());
    EXPECT_LE(rotated.AngleTo(back), gimbalLockTolerance);

    // Negative pitch pole
    Quat negativePole = Quat::FromEuler(Vec3F(0.0f, -Math::Deg2rad(90.0f), 0.7f));
    Quat rotatedNegative = Quat::FromAxisAngle(negativePole*Vec3F(1, 0, 0), -0.4f)*negativePole;

    back = Quat::FromEuler(rotatedNegative.ToEuler());
    EXPECT_LE(rotatedNegative.AngleTo(back), gimbalLockTolerance);
}

TEST(QuatEuler, RoundTripAwayFromGimbalUnchanged)
{
    for (auto& euler : { Vec3F(0.3f, 0.2f, 0.4f), Vec3F(-1.0f, 0.8f, 2.0f), Vec3F(0.0f, 0.0f, 1.2f) })
    {
        Quat source = Quat::FromEuler(euler);
        Quat back = Quat::FromEuler(source.ToEuler());
        EXPECT_LE(source.AngleTo(back), rotationTolerance);
    }
}

TEST(QuatEuler, GimbalLockKeepsCollapsedAngleInZ)
{
    float quarterTurn = Math::Sqrt(0.5f);
    Quat yaw = Quat::FromAxisAngle(Vec3F::ZAxis(), 0.4f);

    Vec3F positivePole = (yaw*Quat(0.0f, quarterTurn, 0.0f, quarterTurn)).ToEuler();
    EXPECT_EQ(positivePole.x, 0.0f);
    EXPECT_EQ(positivePole.y, Math::PI()*0.5f);
    EXPECT_NEAR(positivePole.z, 0.4f, 1e-6f);

    Vec3F negativePole = (yaw*Quat(0.0f, -quarterTurn, 0.0f, quarterTurn)).ToEuler();
    EXPECT_EQ(negativePole.x, 0.0f);
    EXPECT_EQ(negativePole.y, -Math::PI()*0.5f);
    EXPECT_NEAR(negativePole.z, 0.4f, 1e-6f);
}

TEST(QuatEuler, GimbalLockTakesRotationsComposedAtPole)
{
    for (float pole : { Math::PI()*0.5f, -Math::PI()*0.5f })
    {
        for (float part : { 0.1f, 0.3f, 0.45f, 0.7f, 0.9f })
        {
            Quat turnedToPole = Quat::FromAxisAngle(Vec3F::YAxis(), pole*part)*
                                Quat::FromEuler(Vec3F(0.3f, pole*(1.0f - part), 0.0f));
            Quat yawed = Quat::FromAxisAngle(Vec3F::ZAxis(), 0.7f)*turnedToPole;

            Vec3F position, scale;
            Quat decomposed;
            Mat4::TRS(Vec3F(1.0f, 2.0f, 3.0f), yawed, Vec3F(2.0f, 0.3f, 1.7f)).Decompose(position, decomposed, scale);

            for (auto& rotation : { turnedToPole, yawed, decomposed })
            {
                Vec3F euler = rotation.ToEuler();
                EXPECT_EQ(euler.x, 0.0f);
                EXPECT_EQ(euler.y, pole);
                EXPECT_LE(rotation.AngleTo(Quat::FromEuler(euler)), gimbalLockTolerance);
            }
        }
    }
}

TEST(QuatEuler, RoundTripNextToGimbalLock)
{
    for (float pole : { Math::PI()*0.5f, -Math::PI()*0.5f })
    {
        for (float distance : { 1e-2f, 2e-3f, 1e-3f, 1e-4f, 1e-5f })
        {
            Quat source = Quat::FromEuler(Vec3F(0.3f, pole > 0.0f ? pole - distance : pole + distance, 0.7f));
            Quat back = Quat::FromEuler(source.ToEuler());
            EXPECT_LE(source.AngleTo(back), rotationTolerance);
        }
    }
}
