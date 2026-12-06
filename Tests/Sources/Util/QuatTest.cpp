#include "o2/stdafx.h"
#include <gtest/gtest.h>
#include "o2/Utils/Math/Quaternion.h"

using namespace o2;

static const float rotationTolerance = 1e-6f;

static void ExpectVecNear(const Vec3F& a, const Vec3F& b, float tolerance = 1e-6f)
{
    EXPECT_NEAR(a.x, b.x, tolerance);
    EXPECT_NEAR(a.y, b.y, tolerance);
    EXPECT_NEAR(a.z, b.z, tolerance);
}

static void ExpectQuatNear(const Quat& a, const Quat& b, float tolerance = 1e-6f)
{
    EXPECT_NEAR(a.x, b.x, tolerance);
    EXPECT_NEAR(a.y, b.y, tolerance);
    EXPECT_NEAR(a.z, b.z, tolerance);
    EXPECT_NEAR(a.w, b.w, tolerance);
}

static void ExpectSameRotation(const Quat& a, const Quat& b, float tolerance = rotationTolerance)
{
    EXPECT_NEAR(a.Length(), 1.0f, 1e-6f);
    EXPECT_NEAR(b.Length(), 1.0f, 1e-6f);
    EXPECT_LE(a.AngleTo(b), tolerance);
}

static Vector<Quat> SampleRotations()
{
    return { Quat::Identity(),
             Quat::FromAxisAngle(Vec3F(1.0f, 2.0f, 3.0f), 0.7f),
             Quat::FromAxisAngle(Vec3F(-0.3f, 0.5f, 0.8f), 2.9f),
             Quat::FromAxisAngle(Vec3F::ZAxis(), 1e-3f),
             Quat::FromEuler(Vec3F(0.3f, -0.5f, 1.1f)),
             Quat::FromEuler(Vec3F(-2.0f, 1.2f, 3.0f)) };
}

TEST(Quat, Identity) {
    Quat q;
    ExpectQuatNear(q, Quat::Identity(), 0.0f);

    Vec3F v(1.0f, 2.0f, 3.0f);
    ExpectVecNear(q*v, v, 0.0f);
    EXPECT_EQ(q.Length(), 1.0f);
}

TEST(Quat, AxisAngleRotation) {
    float halfPi = Math::PI()*0.5f;

    Quat aboutZ = Quat::FromAxisAngle(Vec3F::ZAxis(), halfPi);
    ExpectVecNear(aboutZ*Vec3F::XAxis(), Vec3F::YAxis());

    Quat aboutX = Quat::FromAxisAngle(Vec3F::XAxis(), halfPi);
    ExpectVecNear(aboutX*Vec3F::YAxis(), Vec3F::ZAxis());

    Quat aboutY = Quat::FromAxisAngle(Vec3F::YAxis(), halfPi);
    ExpectVecNear(aboutY*Vec3F::ZAxis(), Vec3F::XAxis());
}

TEST(Quat, FromAxisAngleIgnoresAxisLength) {
    ExpectQuatNear(Quat::FromAxisAngle(Vec3F(0.0f, 0.0f, 25.0f), 0.7f), Quat::FromAxisAngle(Vec3F::ZAxis(), 0.7f));
}

TEST(Quat, FromAxisAngleOfZeroAxisIsIdentity) {
    ExpectQuatNear(Quat::FromAxisAngle(Vec3F(), Math::PI()), Quat::Identity(), 0.0f);
}

TEST(Quat, EulerRoundTrip) {
    Vec3F angles(0.3f, -0.5f, 1.1f);
    Vec3F back = Quat::FromEuler(angles).ToEuler();
    ExpectVecNear(back, angles);

    Vec3F zAngles(0.0f, 0.0f, 0.7f);
    Quat qz = Quat::FromEuler(zAngles);
    Quat axisZ = Quat::FromAxisAngle(Vec3F::ZAxis(), 0.7f);
    ExpectQuatNear(qz, axisZ);
}

TEST(Quat, EulerOrderIsXThenYThenZ) {
    Vec3F angles(0.3f, -0.5f, 1.1f);
    Quat sequential = Quat::FromAxisAngle(Vec3F::ZAxis(), angles.z)*Quat::FromAxisAngle(Vec3F::YAxis(), angles.y)*
                      Quat::FromAxisAngle(Vec3F::XAxis(), angles.x);

    ExpectQuatNear(Quat::FromEuler(angles), sequential);
}

TEST(Quat, ToEulerAnglesAreInCanonicalRanges) {
    for (auto& rotation : SampleRotations())
    {
        Vec3F euler = rotation.ToEuler();
        EXPECT_GT(euler.x, -Math::PI());
        EXPECT_LE(euler.x, Math::PI());
        EXPECT_GE(euler.y, -Math::PI()*0.5f);
        EXPECT_LE(euler.y, Math::PI()*0.5f);
        EXPECT_GT(euler.z, -Math::PI());
        EXPECT_LE(euler.z, Math::PI());

        ExpectSameRotation(Quat::FromEuler(euler), rotation);
    }
}

TEST(Quat, ToEulerIgnoresQuaternionSignAndLength) {
    for (auto& rotation : SampleRotations())
    {
        ExpectVecNear(rotation.ToEuler(), (-rotation).ToEuler());
        ExpectVecNear(rotation.ToEuler(), (rotation*3.0f).ToEuler());
    }
}

TEST(Quat, ToEulerOfZeroQuaternionIsZero) {
    ExpectVecNear(Quat(0.0f, 0.0f, 0.0f, 0.0f).ToEuler(), Vec3F(), 0.0f);
}

TEST(Quat, Composition) {
    Quat a = Quat::FromAxisAngle(Vec3F::XAxis(), 0.6f);
    Quat b = Quat::FromAxisAngle(Vec3F::ZAxis(), -1.2f);
    Vec3F v(1.0f, 2.0f, 3.0f);

    ExpectVecNear((b*a)*v, b*(a*v));

    Quat halfTwice = Quat::FromAxisAngle(Vec3F::YAxis(), 0.4f)*Quat::FromAxisAngle(Vec3F::YAxis(), 0.4f);
    Quat full = Quat::FromAxisAngle(Vec3F::YAxis(), 0.8f);
    ExpectQuatNear(halfTwice, full);
}

TEST(Quat, Inverse) {
    Quat q = Quat::FromEuler(Vec3F(0.3f, 0.8f, -0.4f));
    Vec3F v(1.0f, -2.0f, 3.0f);

    ExpectQuatNear(q*q.Inverted(), Quat::Identity());
    ExpectVecNear(q.Inverted()*(q*v), v);
}

TEST(Quat, NormalizeAndDot) {
    Quat q(2.0f, 0.0f, 0.0f, 0.0f);
    Quat n = q.Normalized();
    EXPECT_EQ(n.Length(), 1.0f);
    EXPECT_EQ(n.x, 1.0f);

    EXPECT_EQ(Quat::Identity().Dot(Quat::Identity()), 1.0f);
}

TEST(Quat, ComponentwiseOperators) {
    Quat a(1.0f, -2.0f, 3.0f, 4.0f);
    Quat b(0.5f, 0.25f, -1.0f, 2.0f);

    ExpectQuatNear(-a, Quat(-1.0f, 2.0f, -3.0f, -4.0f), 0.0f);
    ExpectQuatNear(a + b, Quat(1.5f, -1.75f, 2.0f, 6.0f), 0.0f);
    ExpectQuatNear(a - b, Quat(0.5f, -2.25f, 4.0f, 2.0f), 0.0f);
    ExpectQuatNear(a*2.0f, Quat(2.0f, -4.0f, 6.0f, 8.0f), 0.0f);
}

TEST(Quat, NegatedQuaternionIsSameRotation) {
    Vec3F v(1.0f, -2.0f, 3.0f);

    for (auto& rotation : SampleRotations())
    {
        ExpectVecNear((-rotation)*v, rotation*v, 0.0f);
        EXPECT_EQ(rotation.AngleTo(-rotation), 0.0f);
    }
}

TEST(Quat, ExpOfZeroIsIdentity) {
    ExpectQuatNear(Quat::Exp(Vec3F()), Quat::Identity(), 0.0f);
}

TEST(Quat, LogOfIdentityIsZero) {
    ExpectVecNear(Quat::Identity().Log(), Vec3F(), 0.0f);
    ExpectVecNear((-Quat::Identity()).Log(), Vec3F(), 0.0f);
}

TEST(Quat, ExpIsRotationAroundVectorByItsDoubleLength) {
    Vec3F axis = Vec3F(1.0f, 2.0f, -2.0f).Normalized();

    for (float angle : { 1e-4f, 0.3f, 1.7f, 3.0f })
        ExpectQuatNear(Quat::Exp(axis*(angle*0.5f)), Quat::FromAxisAngle(axis, angle));
}

TEST(Quat, ExpIsInverseOfLog) {
    for (auto& rotation : SampleRotations())
        ExpectSameRotation(Quat::Exp(rotation.Log()), rotation);
}

TEST(Quat, LogIsInverseOfExp) {
    for (auto& halfAngle : { Vec3F(0.1f, -0.2f, 0.3f), Vec3F(1.0f, 0.5f, -0.8f), Vec3F(0.0f, 1.5f, 0.0f) })
        ExpectVecNear(Quat::Exp(halfAngle).Log(), halfAngle);
}

TEST(Quat, ExpOfNegatedVectorIsInverted) {
    Vec3F halfAngle(0.4f, -0.7f, 0.2f);
    ExpectQuatNear(Quat::Exp(halfAngle*-1.0f), Quat::Exp(halfAngle).Inverted(), 0.0f);
}

TEST(Quat, LogIgnoresQuaternionSignAndLength) {
    for (auto& rotation : SampleRotations())
    {
        ExpectVecNear((-rotation).Log(), rotation.Log(), 0.0f);
        ExpectVecNear((rotation*3.0f).Log(), rotation.Log());
    }
}

TEST(Quat, LogIsNotLongerThanQuarterTurn) {
    Vec3F halfAngle = Quat::FromAxisAngle(Vec3F::ZAxis(), Math::PI()*1.5f).Log();
    ExpectVecNear(halfAngle, Vec3F(0.0f, 0.0f, -Math::PI()*0.25f));
}

TEST(Quat, PowZeroIsIdentity) {
    for (auto& rotation : SampleRotations())
        ExpectQuatNear(rotation.Pow(0.0f), Quat::Identity(), 0.0f);
}

TEST(Quat, PowOneIsSameRotation) {
    for (auto& rotation : SampleRotations())
        ExpectSameRotation(rotation.Pow(1.0f), rotation);
}

TEST(Quat, PowMinusOneIsInverted) {
    for (auto& rotation : SampleRotations())
        ExpectSameRotation(rotation.Pow(-1.0f), rotation.Inverted());
}

TEST(Quat, PowTwoIsRotationAppliedTwice) {
    for (auto& rotation : SampleRotations())
        ExpectSameRotation(rotation.Pow(2.0f), rotation*rotation);
}

TEST(Quat, PowHalfAppliedTwiceIsRotation) {
    for (auto& rotation : SampleRotations())
    {
        Quat half = rotation.Pow(0.5f);
        ExpectSameRotation(half*half, rotation);
    }
}

TEST(Quat, PowersOfOneRotationAddUp) {
    for (auto& rotation : SampleRotations())
        ExpectSameRotation(rotation.Pow(0.3f)*rotation.Pow(0.45f), rotation.Pow(0.75f));
}

TEST(Quat, AngleToIsAngleOfRelativeRotation) {
    Quat base = Quat::FromEuler(Vec3F(0.3f, -0.5f, 1.1f));

    for (float angle : { 0.0f, 1e-3f, 0.5f, 2.0f, 3.1f })
    {
        Quat turned = base*Quat::FromAxisAngle(Vec3F(1.0f, 1.0f, -2.0f), angle);
        EXPECT_NEAR(base.AngleTo(turned), angle, rotationTolerance);
        EXPECT_NEAR(turned.AngleTo(base), angle, rotationTolerance);
    }
}

TEST(Quat, AngleToTakesShortestArc) {
    Quat turned = Quat::FromAxisAngle(Vec3F::YAxis(), Math::PI()*1.5f);
    EXPECT_NEAR(Quat::Identity().AngleTo(turned), Math::PI()*0.5f, rotationTolerance);
}

TEST(Quat, AxesAreRotatedCoordinateAxes) {
    for (auto& rotation : SampleRotations())
    {
        ExpectVecNear(rotation.GetXAxis(), rotation*Vec3F::XAxis());
        ExpectVecNear(rotation.GetYAxis(), rotation*Vec3F::YAxis());
        ExpectVecNear(rotation.GetZAxis(), rotation*Vec3F::ZAxis());
    }
}

TEST(Quat, FromAxesIsInverseOfAxes) {
    for (auto& rotation : SampleRotations())
        ExpectSameRotation(Quat::FromAxes(rotation.GetXAxis(), rotation.GetYAxis(), rotation.GetZAxis()), rotation);
}

TEST(Quat, FromAxesOfCoordinateAxesIsIdentity) {
    ExpectQuatNear(Quat::FromAxes(Vec3F::XAxis(), Vec3F::YAxis(), Vec3F::ZAxis()), Quat::Identity(), 0.0f);
}

TEST(Quat, FromAxesOfHalfTurnsAroundEachAxis) {
    for (int axis = 0; axis < 3; axis++)
    {
        Quat halfTurn = Quat::FromAxisAngle(Vec3F::Axis(axis), Math::PI());
        ExpectSameRotation(Quat::FromAxes(halfTurn.GetXAxis(), halfTurn.GetYAxis(), halfTurn.GetZAxis()), halfTurn);
    }
}

TEST(Quat, SlerpEndpointsAndMidpoint) {
    Quat a = Quat::Identity();
    Quat b = Quat::FromAxisAngle(Vec3F::ZAxis(), Math::PI()*0.5f);

    ExpectQuatNear(Quat::Slerp(a, b, 0.0f), a);
    ExpectQuatNear(Quat::Slerp(a, b, 1.0f), b);

    Quat mid = Quat::Slerp(a, b, 0.5f);
    Quat expected = Quat::FromAxisAngle(Vec3F::ZAxis(), Math::PI()*0.25f);
    ExpectQuatNear(mid, expected);
}

TEST(Quat, SlerpIsPowerOfRelativeRotation) {
    Quat a = Quat::FromEuler(Vec3F(0.3f, -0.5f, 1.1f));

    for (auto& b : SampleRotations())
    {
        for (float coef : { 0.0f, 0.25f, 0.5f, 0.9f, 1.0f })
            ExpectSameRotation(Quat::Slerp(a, b, coef), a*(a.Inverted()*b).Pow(coef));
    }
}

TEST(Quat, SlerpAndNlerpTakeShortestArc) {
    Quat a = Quat::FromAxisAngle(Vec3F::ZAxis(), 0.2f);
    Quat b = -Quat::FromAxisAngle(Vec3F::ZAxis(), 0.6f);
    Quat middle = Quat::FromAxisAngle(Vec3F::ZAxis(), 0.4f);

    ExpectSameRotation(Quat::Slerp(a, b, 0.5f), middle);
    ExpectSameRotation(Quat::Nlerp(a, b, 0.5f), middle);
}

TEST(Quat, NlerpEndpointsAndMidpoint) {
    Quat a = Quat::FromEuler(Vec3F(0.3f, -0.5f, 1.1f));
    Quat b = Quat::FromEuler(Vec3F(-1.0f, 0.4f, 2.0f));

    ExpectQuatNear(Quat::Nlerp(a, b, 0.0f), a);
    ExpectQuatNear(Quat::Nlerp(a, b, 1.0f), b);
    ExpectSameRotation(Quat::Nlerp(a, b, 0.5f), Quat::Slerp(a, b, 0.5f));
}

TEST(Quat, NlerpIsUnitQuaternion) {
    Quat a = Quat::FromEuler(Vec3F(0.3f, -0.5f, 1.1f));
    Quat b = Quat::FromEuler(Vec3F(-2.0f, 1.2f, 3.0f));

    for (float coef : { 0.1f, 0.35f, 0.5f, 0.8f })
        EXPECT_NEAR(Quat::Nlerp(a, b, coef).Length(), 1.0f, 1e-6f);
}

TEST(Quat, FromToRotationMapsFromToTo) {
    struct Case { Vec3F from, to; };
    Case cases[] =
    {
        { Vec3F::YAxis(), Vec3F::XAxis() },
        { Vec3F::YAxis(), Vec3F::ZAxis() },
        { Vec3F(1.0f, 2.0f, -0.5f), Vec3F(-3.0f, 0.2f, 1.0f) },
        { Vec3F::XAxis(), Vec3F::XAxis() },
    };

    for (auto& c : cases)
    {
        Quat rotation = Quat::FromToRotation(c.from, c.to);
        EXPECT_NEAR(rotation.Length(), 1.0f, 1e-6f);
        ExpectVecNear(rotation*c.from.Normalized(), c.to.Normalized());
    }
}

TEST(Quat, FromToRotationIsShortestArc) {
    Vec3F from(1.0f, 2.0f, -0.5f), to(-3.0f, 0.2f, 1.0f);
    Quat rotation = Quat::FromToRotation(from, to);

    Vec3F halfAngle = rotation.Log();

    EXPECT_NEAR(halfAngle.Dot(from), 0.0f, 1e-6f);
    EXPECT_NEAR(halfAngle.Dot(to), 0.0f, 1e-6f);
    EXPECT_NEAR(halfAngle.Length()*2.0f, Math::ACos(from.Normalized().Dot(to.Normalized())), 1e-6f);
}

TEST(Quat, FromToRotationIgnoresVectorsLengths) {
    Vec3F from(1.0f, 2.0f, -0.5f), to(-3.0f, 0.2f, 1.0f);
    ExpectQuatNear(Quat::FromToRotation(from*1e-20f, to*1e15f), Quat::FromToRotation(from, to));
}

TEST(Quat, FromToRotationOfZeroVectorIsIdentity) {
    ExpectQuatNear(Quat::FromToRotation(Vec3F(), Vec3F::XAxis()), Quat::Identity(), 0.0f);
    ExpectQuatNear(Quat::FromToRotation(Vec3F::XAxis(), Vec3F()), Quat::Identity(), 0.0f);
}

TEST(Quat, FromToRotationOppositeVectorsGiveHalfTurn) {
    struct Case { Vec3F from; };
    Case cases[] = { { Vec3F::XAxis() }, { Vec3F::YAxis() }, { Vec3F::ZAxis() }, { Vec3F(1.0f, 1.0f, 1.0f) },
                     { Vec3F(3e30f, -1e30f, 2e30f) }, { Vec3F(0.0f, 1e-30f, -2e-30f) } };

    for (auto& c : cases)
    {
        Vec3F from = c.from.Normalized();
        Quat rotation = Quat::FromToRotation(c.from, c.from*-1.0f);
        EXPECT_NEAR(rotation.Length(), 1.0f, 1e-6f);
        ExpectVecNear(rotation*from, from*-1.0f);
    }
}

TEST(Quat, FromToRotationFromYMatchesAxisRotations) {
    // The gizmos orient +Y geometry along axes through this rotation
    ExpectVecNear(Quat::FromToRotation(Vec3F::YAxis(), Vec3F::Axis(0))*Vec3F::YAxis(), Vec3F::XAxis());
    ExpectVecNear(Quat::FromToRotation(Vec3F::YAxis(), Vec3F::Axis(1))*Vec3F::YAxis(), Vec3F::YAxis());
    ExpectVecNear(Quat::FromToRotation(Vec3F::YAxis(), Vec3F::Axis(2))*Vec3F::YAxis(), Vec3F::ZAxis());
}

TEST(Quat, LookRotationPointsZAlongForwardAndKeepsUpInYZPlane) {
    Vec3F forward(1.0f, 2.0f, -0.5f), up(0.2f, 1.0f, 0.1f);
    Quat rotation = Quat::LookRotation(forward, up);

    EXPECT_NEAR(rotation.Length(), 1.0f, 1e-6f);
    ExpectVecNear(rotation.GetZAxis(), forward.Normalized());
    EXPECT_NEAR(rotation.GetXAxis().Dot(up), 0.0f, 1e-6f);
    EXPECT_GT(rotation.GetYAxis().Dot(up), 0.0f);
}

TEST(Quat, LookRotationAlongZWithDefaultUpIsIdentity) {
    ExpectQuatNear(Quat::LookRotation(Vec3F::ZAxis()), Quat::Identity(), 0.0f);
}

TEST(Quat, LookRotationWithForwardCollinearToUpPointsZAlongForward) {
    for (auto& forward : { Vec3F::YAxis(), Vec3F::YAxis()*-3.0f })
    {
        Quat rotation = Quat::LookRotation(forward, Vec3F::YAxis());
        EXPECT_NEAR(rotation.Length(), 1.0f, 1e-6f);
        ExpectVecNear(rotation.GetZAxis(), forward.Normalized());
    }
}

TEST(Quat, LookRotationOfZeroForwardIsIdentity) {
    ExpectQuatNear(Quat::LookRotation(Vec3F()), Quat::Identity(), 0.0f);
}
