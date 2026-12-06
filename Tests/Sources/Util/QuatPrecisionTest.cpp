#include "o2/stdafx.h"
#include <gtest/gtest.h>
#include <random>

#include "o2/Utils/Math/Math.h"
#include "o2/Utils/Math/Quaternion.h"

using namespace o2;

namespace
{
    typedef Vec3<double> Vec3D;

    // A few float rounding steps, each up to 6e-8 of the value
    const double relativeTolerance = 3e-7;

    const double angleTolerance = 1e-6;

    const double pi = 3.14159265358979323846;

    struct QuatD
    {
        double x, y, z, w;

        QuatD(double x, double y, double z, double w):
            x(x), y(y), z(z), w(w)
        {}

        QuatD(const Quat& q):
            x(q.x), y(q.y), z(q.z), w(q.w)
        {}

        QuatD operator*(const QuatD& v) const
        {
            return QuatD(w*v.x + x*v.w + y*v.z - z*v.y,
                         w*v.y + y*v.w + z*v.x - x*v.z,
                         w*v.z + z*v.w + x*v.y - y*v.x,
                         w*v.w - x*v.x - y*v.y - z*v.z);
        }

        QuatD Inverted() const
        {
            return QuatD(-x, -y, -z, w);
        }
    };

    double Length(const Vec3D& v)
    {
        return sqrt(v.SqrLength());
    }

    QuatD ExpD(const Vec3D& halfAngle)
    {
        double angle = Length(halfAngle);
        double snScale = angle > 0.0 ? sin(angle)/angle : 1.0;
        return QuatD(halfAngle.x*snScale, halfAngle.y*snScale, halfAngle.z*snScale, cos(angle));
    }

    Vec3D LogD(const QuatD& q)
    {
        double sign = q.w < 0.0 ? -1.0 : 1.0;
        Vec3D sn(q.x*sign, q.y*sign, q.z*sign);
        double snLength = Length(sn);
        return snLength > 0.0 ? sn*(atan2(snLength, q.w*sign)/snLength) : Vec3D();
    }

    QuatD FromAxisAngleD(const Vec3D& axis, double angle)
    {
        return ExpD(axis*(angle*0.5/Length(axis)));
    }

    QuatD SlerpD(const QuatD& a, const QuatD& b, double coef)
    {
        return a*ExpD(LogD(a.Inverted()*b)*coef);
    }

    Vec3D RotateD(const QuatD& q, const Vec3D& v)
    {
        QuatD rotated = q*QuatD(v.x, v.y, v.z, 0.0)*q.Inverted();
        return Vec3D(rotated.x, rotated.y, rotated.z);
    }

    double AngleBetween(const QuatD& a, const QuatD& b)
    {
        QuatD relative = a.Inverted()*b;
        return 2.0*atan2(Length(Vec3D(relative.x, relative.y, relative.z)), fabs(relative.w));
    }

    Quat ToFloat(const QuatD& q)
    {
        return Quat((float)q.x, (float)q.y, (float)q.z, (float)q.w);
    }

    Vec3F ToFloat(const Vec3D& v)
    {
        return Vec3F((float)v.x, (float)v.y, (float)v.z);
    }

    void ExpectRelativelyNear(double actual, double expected, double tolerance = relativeTolerance)
    {
        EXPECT_LE(fabs(actual - expected), tolerance*fabs(expected)) << actual << " instead of " << expected;
    }

    void ExpectRelativelyNear(const Vec3F& actual, const Vec3D& expected, double tolerance = relativeTolerance)
    {
        EXPECT_LE(Length(Vec3D(actual) - expected), tolerance*Length(expected))
            << "(" << actual.x << "; " << actual.y << "; " << actual.z << ") instead of ("
            << expected.x << "; " << expected.y << "; " << expected.z << ")";
    }

    void ExpectSameRotation(const Quat& actual, const QuatD& expected, double tolerance = angleTolerance)
    {
        EXPECT_NEAR(actual.Length(), 1.0f, 1e-6f);
        EXPECT_LE(AngleBetween(actual, expected), tolerance);
    }

    // The same sequence on every platform, unlike the standard distributions
    struct RandomSource
    {
        std::mt19937 generator = std::mt19937(2026);

        double Unit()
        {
            return generator()/4294967296.0;
        }

        double Range(double min, double max)
        {
            return min + (max - min)*Unit();
        }

        Vec3D Direction()
        {
            for (;;)
            {
                Vec3D v(Range(-1.0, 1.0), Range(-1.0, 1.0), Range(-1.0, 1.0));
                if (v.SqrLength() > 0.01 && v.SqrLength() < 1.0)
                    return v/Length(v);
            }
        }

        double Magnitude(double minExponent, double maxExponent)
        {
            return pow(10.0, Range(minExponent, maxExponent));
        }
    };

    const Vec3D testDirection(2.0/7.0, -3.0/7.0, 6.0/7.0);

    const Vector<double> halfAngles = { 1e-30, 1e-18, 1e-10, 1e-6, 9e-5, 1.1e-4, 9e-4, 1.1e-3, 1e-2,
                                        0.1, 1.0, 1.5, pi/2 - 1e-3 };

    const Vector<double> measurableAngles = { 1e-18, 1e-10, 1e-6, 1e-4, 4e-4, 1e-3, 1e-2, 0.1, 1.0, 3.0, pi - 1e-3 };
}

TEST(QuatPrecision, ExpKeepsRelativePrecision) {
    for (double length : halfAngles)
    {
        Vec3F halfAngle = ToFloat(testDirection*length);
        QuatD expected = ExpD(halfAngle);
        Quat actual = Quat::Exp(halfAngle);

        ExpectRelativelyNear(Vec3F(actual.x, actual.y, actual.z), Vec3D(expected.x, expected.y, expected.z));
        EXPECT_NEAR(actual.w, expected.w, relativeTolerance);
    }
}

TEST(QuatPrecision, LogKeepsRelativePrecision) {
    for (double length : halfAngles)
    {
        Quat rotation = ToFloat(ExpD(testDirection*length));
        ExpectRelativelyNear(rotation.Log(), LogD(rotation));
    }
}

TEST(QuatPrecision, LogOfExpRestoresHalfAngle) {
    for (double length : halfAngles)
    {
        for (double sign : { 1.0, -1.0 })
        {
            Vec3F halfAngle = ToFloat(testDirection*(length*sign));
            ExpectRelativelyNear(Quat::Exp(halfAngle).Log(), halfAngle);
        }
    }
}

TEST(QuatPrecision, LogIgnoresQuaternionLength) {
    for (double length : halfAngles)
    {
        Quat rotation = ToFloat(ExpD(testDirection*length));

        for (float scale : { 1e-5f, 0.3f, 3.0f, 1e5f })
            ExpectRelativelyNear((rotation*scale).Log(), LogD(rotation));
    }
}

TEST(QuatPrecision, LogOfZeroQuaternionIsZero) {
    Vec3F halfAngle = Quat(0.0f, 0.0f, 0.0f, 0.0f).Log();
    EXPECT_EQ(halfAngle.x, 0.0f);
    EXPECT_EQ(halfAngle.y, 0.0f);
    EXPECT_EQ(halfAngle.z, 0.0f);
}

TEST(QuatPrecision, PowKeepsRelativePrecisionOfSmallRotations) {
    for (double length : { 1e-30, 1e-18, 1e-10, 1e-6, 9e-5, 1.1e-4, 1e-3 })
    {
        Vec3F halfAngle = ToFloat(testDirection*length);
        Quat rotation = Quat::Exp(halfAngle);

        for (float power : { -1.0f, 0.5f, 2.0f, 100.0f })
        {
            Quat actual = rotation.Pow(power);
            QuatD expected = ExpD(LogD(rotation)*power);
            ExpectRelativelyNear(Vec3F(actual.x, actual.y, actual.z), Vec3D(expected.x, expected.y, expected.z));
        }
    }
}

TEST(QuatPrecision, PowMatchesDoubleReference) {
    RandomSource random;

    for (int i = 0; i < 20000; i++)
    {
        Quat rotation = ToFloat(ExpD(random.Direction()*random.Range(0.0, pi/2)));
        float power = (float)random.Range(-2.0, 2.0);

        // The error of the half-angle vector is multiplied by the power
        ExpectSameRotation(rotation.Pow(power), ExpD(LogD(rotation)*power), angleTolerance*(1.0 + fabs(power)));
    }
}

TEST(QuatPrecision, AngleToKeepsRelativePrecisionOfSmallAngles) {
    for (double angle : measurableAngles)
    {
        Quat rotation = ToFloat(FromAxisAngleD(testDirection, angle));
        double expected = AngleBetween(Quat::Identity(), rotation);

        ExpectRelativelyNear(Quat::Identity().AngleTo(rotation), expected);
        ExpectRelativelyNear(rotation.AngleTo(Quat::Identity()), expected);
    }
}

TEST(QuatPrecision, AngleToMatchesDoubleReference) {
    RandomSource random;

    for (int i = 0; i < 20000; i++)
    {
        Quat a = ToFloat(ExpD(random.Direction()*random.Range(0.0, pi)));
        Quat b = ToFloat(QuatD(a)*FromAxisAngleD(random.Direction(), random.Magnitude(-6.0, 0.5)));

        EXPECT_NEAR(a.AngleTo(b), AngleBetween(a, b), angleTolerance);
    }
}

TEST(QuatPrecision, NlerpOfCloseRotationsMatchesSlerp) {
    Quat a = ToFloat(FromAxisAngleD(Vec3D(1, 2, 3), 0.7));

    for (double angle : { 1e-10, 1e-6, 1e-3, 1e-2 })
    {
        Quat b = ToFloat(QuatD(a)*FromAxisAngleD(Vec3D(0.3, -0.5, 0.8), angle));

        for (int step = 0; step <= 20; step++)
        {
            float coef = (float)step/20.0f;
            ExpectSameRotation(Quat::Nlerp(a, b, coef), SlerpD(a, b, coef));
        }
    }
}

TEST(QuatPrecision, AxesMatchDoubleReference) {
    RandomSource random;

    for (int i = 0; i < 20000; i++)
    {
        Quat rotation = ToFloat(ExpD(random.Direction()*random.Range(0.0, pi)));

        EXPECT_LE(Length(Vec3D(rotation.GetXAxis()) - RotateD(rotation, Vec3D(1, 0, 0))), 2.0*relativeTolerance);
        EXPECT_LE(Length(Vec3D(rotation.GetYAxis()) - RotateD(rotation, Vec3D(0, 1, 0))), 2.0*relativeTolerance);
        EXPECT_LE(Length(Vec3D(rotation.GetZAxis()) - RotateD(rotation, Vec3D(0, 0, 1))), 2.0*relativeTolerance);
    }
}

TEST(QuatPrecision, FromAxesMatchesDoubleReference) {
    RandomSource random;

    for (int i = 0; i < 20000; i++)
    {
        double angle = i%2 == 0 ? random.Range(0.0, pi) : pi - random.Magnitude(-7.0, -1.0);
        QuatD rotation = FromAxisAngleD(random.Direction(), angle);

        Quat actual = Quat::FromAxes(ToFloat(RotateD(rotation, Vec3D(1, 0, 0))),
                                     ToFloat(RotateD(rotation, Vec3D(0, 1, 0))),
                                     ToFloat(RotateD(rotation, Vec3D(0, 0, 1))));

        ExpectSameRotation(actual, rotation);
    }
}
