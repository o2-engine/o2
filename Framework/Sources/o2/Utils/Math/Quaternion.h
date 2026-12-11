#pragma once

#include "o2/Utils/Math/Math.h"
#include "o2/Utils/Math/Vector3.h"

namespace o2
{
    class Quat
    {
    public:
        float x;
        float y;
        float z;
        float w;

    public:
        inline Quat();
        inline Quat(float vx, float vy, float vz, float vw);

        inline bool operator==(const Quat& v) const;
        inline bool operator!=(const Quat& v) const;

        inline Quat operator-() const;
        inline Quat operator+(const Quat& v) const;
        inline Quat operator-(const Quat& v) const;
        inline Quat operator*(float v) const;

        inline Quat operator*(const Quat& v) const;
        inline Quat operator*=(const Quat& v);

        inline Vec3F operator*(const Vec3F& v) const;

        inline float Dot(const Quat& v) const;

        inline float Length() const;
        inline float SqrLength() const;

        inline Quat Normalized() const;
        inline void Normalize();

        inline Quat Inverted() const;

        // Rotation axis scaled by half the angle
        inline Vec3F Log() const;

        inline Quat Pow(float power) const;

        inline float AngleTo(const Quat& other) const;

        inline Vec3F GetXAxis() const;
        inline Vec3F GetYAxis() const;
        inline Vec3F GetZAxis() const;

        // Euler angles order: rotation around X, then Y, then Z (v' = Rz*Ry*Rx*v)
        inline Vec3F ToEuler() const;

        static inline Quat Identity();
        static inline Quat FromAxisAngle(const Vec3F& axis, float rad);
        static inline Quat FromEuler(const Vec3F& radians);

        static inline Quat Exp(const Vec3F& halfAngle);

        static inline Quat FromAxes(const Vec3F& xAxis, const Vec3F& yAxis, const Vec3F& zAxis);

        // Returns the shortest arc rotation mapping direction from to direction to
        static inline Quat FromToRotation(const Vec3F& from, const Vec3F& to);

        static inline Quat LookRotation(const Vec3F& forward, const Vec3F& up = Vec3F::YAxis());

        static inline Quat Slerp(const Quat& a, const Quat& b, float coef);
        static inline Quat Nlerp(const Quat& a, const Quat& b, float coef);
    };

    Quat::Quat():
        x(0), y(0), z(0), w(1.0f)
    {}

    Quat::Quat(float vx, float vy, float vz, float vw):
        x(vx), y(vy), z(vz), w(vw)
    {}

    bool Quat::operator==(const Quat& v) const
    {
        return Math::Abs(x - v.x) < 0.001f && Math::Abs(y - v.y) < 0.001f &&
               Math::Abs(z - v.z) < 0.001f && Math::Abs(w - v.w) < 0.001f;
    }

    bool Quat::operator!=(const Quat& v) const
    {
        return !(*this == v);
    }

    Quat Quat::operator-() const
    {
        return Quat(-x, -y, -z, -w);
    }

    Quat Quat::operator+(const Quat& v) const
    {
        return Quat(x + v.x, y + v.y, z + v.z, w + v.w);
    }

    Quat Quat::operator-(const Quat& v) const
    {
        return Quat(x - v.x, y - v.y, z - v.z, w - v.w);
    }

    Quat Quat::operator*(float v) const
    {
        return Quat(x*v, y*v, z*v, w*v);
    }

    Quat Quat::operator*(const Quat& v) const
    {
        return Quat(w*v.x + x*v.w + y*v.z - z*v.y,
                    w*v.y + y*v.w + z*v.x - x*v.z,
                    w*v.z + z*v.w + x*v.y - y*v.x,
                    w*v.w - x*v.x - y*v.y - z*v.z);
    }

    Quat Quat::operator*=(const Quat& v)
    {
        *this = *this*v;
        return *this;
    }

    Vec3F Quat::operator*(const Vec3F& v) const
    {
        Vec3F qv(x, y, z);
        Vec3F t = qv.Cross(v)*2.0f;
        return v + t*w + qv.Cross(t);
    }

    float Quat::Dot(const Quat& v) const
    {
        return x*v.x + y*v.y + z*v.z + w*v.w;
    }

    float Quat::Length() const
    {
        return Math::Sqrt(x*x + y*y + z*z + w*w);
    }

    float Quat::SqrLength() const
    {
        return x*x + y*y + z*z + w*w;
    }

    Quat Quat::Normalized() const
    {
        float ln = Length();
        if (ln > 0)
            return *this*(1.0f/ln);

        return Quat();
    }

    void Quat::Normalize()
    {
        *this = this->Normalized();
    }

    Quat Quat::Inverted() const
    {
        return Quat(-x, -y, -z, w);
    }

    Vec3F Quat::Log() const
    {
        Quat shortest = w < 0.0f ? -*this : *this;
        Vec3F sn(shortest.x, shortest.y, shortest.z);
        float snLength = sn.Length();
        float cs = shortest.w;

        if (snLength > 1e-4f*cs)
            return sn*(Math::Atan2F(snLength, cs)/snLength);

        return cs > 0.0f ? sn/cs : Vec3F();
    }

    Quat Quat::Pow(float power) const
    {
        return Exp(Log()*power);
    }

    float Quat::AngleTo(const Quat& other) const
    {
        // Not through the relative rotation: its products fused into FMA (arm64) leave ~1e-8 between q and -q
        double a[4] = { x, y, z, w };
        double b[4] = { other.x, other.y, other.z, other.w };
        double aLength = Math::Sqrt(a[0]*a[0] + a[1]*a[1] + a[2]*a[2] + a[3]*a[3]);
        double bLength = Math::Sqrt(b[0]*b[0] + b[1]*b[1] + b[2]*b[2] + b[3]*b[3]);
        if (aLength == 0.0 || bLength == 0.0)
            return 0.0f;

        double dot = a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];
        double bSign = dot < 0.0 ? -1.0 : 1.0;

        double sqrDifference = 0.0, sqrSum = 0.0;
        for (int i = 0; i < 4; i++)
        {
            double ai = a[i]/aLength, bi = (bSign*b[i])/bLength;
            sqrDifference += (ai - bi)*(ai - bi);
            sqrSum += (ai + bi)*(ai + bi);
        }

        return (float)(4.0*atan2(Math::Sqrt(sqrDifference), Math::Sqrt(sqrSum)));
    }

    Vec3F Quat::GetXAxis() const
    {
        return Vec3F(1.0f - 2.0f*(y*y + z*z), 2.0f*(x*y + w*z), 2.0f*(x*z - w*y));
    }

    Vec3F Quat::GetYAxis() const
    {
        return Vec3F(2.0f*(x*y - w*z), 1.0f - 2.0f*(x*x + z*z), 2.0f*(y*z + w*x));
    }

    Vec3F Quat::GetZAxis() const
    {
        return Vec3F(2.0f*(x*z + w*y), 2.0f*(y*z - w*x), 1.0f - 2.0f*(x*x + y*y));
    }

    Vec3F Quat::ToEuler() const
    {
        // For roll, pitch, yaw around X, Y, Z and c, s the cosine and sine of the half pitch:
        //   (w - y, z + x) = (c - s)*(cos, sin) of (yaw + roll)/2
        //   (w + y, z - x) = (c + s)*(cos, sin) of (yaw - roll)/2
        Vec2F sum(w - y, z + x);
        Vec2F difference(w + y, z - x);
        float sumLength = sum.Length();
        float differenceLength = difference.Length();

        if (sumLength == 0.0f && differenceLength == 0.0f)
            return Vec3F();

        float halfSum = Math::Atan2F(sum.y, sum.x);
        float halfDifference = Math::Atan2F(difference.y, difference.x);

        // Gimbal lock: at pitch +-90 degrees roll and yaw collapse into one angle, kept in z
        const float lockWidth = 8.0f*Math::Epsilon;

        if (sumLength <= lockWidth*differenceLength)
        {
            sumLength = 0.0f;
            halfSum = halfDifference;
        }
        else if (differenceLength <= lockWidth*sumLength)
        {
            differenceLength = 0.0f;
            halfDifference = halfSum;
        }

        return Vec3F(Math::WrapAngle(halfSum - halfDifference),
                     2.0f*Math::Atan2F(differenceLength, sumLength) - Math::PI()*0.5f,
                     Math::WrapAngle(halfSum + halfDifference));
    }

    Quat Quat::Identity()
    {
        return Quat(0, 0, 0, 1.0f);
    }

    Quat Quat::FromAxisAngle(const Vec3F& axis, float rad)
    {
        Vec3F n = axis.Normalized();
        if (n.SqrLength() == 0.0f)
            return Identity();

        float sn = Math::Sin(rad*0.5f);
        return Quat(n.x*sn, n.y*sn, n.z*sn, Math::Cos(rad*0.5f));
    }

    Quat Quat::FromEuler(const Vec3F& radians)
    {
        float cx = Math::Cos(radians.x*0.5f), sx = Math::Sin(radians.x*0.5f);
        float cy = Math::Cos(radians.y*0.5f), sy = Math::Sin(radians.y*0.5f);
        float cz = Math::Cos(radians.z*0.5f), sz = Math::Sin(radians.z*0.5f);

        return Quat(cz*cy*sx - sz*sy*cx,
                    cz*sy*cx + sz*cy*sx,
                    sz*cy*cx - cz*sy*sx,
                    cz*cy*cx + sz*sy*sx);
    }

    Quat Quat::Exp(const Vec3F& halfAngle)
    {
        float angle = halfAngle.Length();

        float snScale = angle > 1e-3f ? Math::Sin(angle)/angle : 1.0f - angle*angle/6.0f;
        Vec3F sn = halfAngle*snScale;

        return Quat(sn.x, sn.y, sn.z, Math::Cos(angle));
    }

    Quat Quat::FromAxes(const Vec3F& xAxis, const Vec3F& yAxis, const Vec3F& zAxis)
    {
        float trace = xAxis.x + yAxis.y + zAxis.z;
        Quat res;

        if (trace > 0.0f)
        {
            float s = Math::Sqrt(trace + 1.0f)*2.0f;
            res = Quat((yAxis.z - zAxis.y)/s, (zAxis.x - xAxis.z)/s, (xAxis.y - yAxis.x)/s, s*0.25f);
        }
        else if (xAxis.x > yAxis.y && xAxis.x > zAxis.z)
        {
            float s = Math::Sqrt(1.0f + xAxis.x - yAxis.y - zAxis.z)*2.0f;
            res = Quat(s*0.25f, (yAxis.x + xAxis.y)/s, (zAxis.x + xAxis.z)/s, (yAxis.z - zAxis.y)/s);
        }
        else if (yAxis.y > zAxis.z)
        {
            float s = Math::Sqrt(1.0f + yAxis.y - xAxis.x - zAxis.z)*2.0f;
            res = Quat((yAxis.x + xAxis.y)/s, s*0.25f, (zAxis.y + yAxis.z)/s, (zAxis.x - xAxis.z)/s);
        }
        else
        {
            float s = Math::Sqrt(1.0f + zAxis.z - xAxis.x - yAxis.y)*2.0f;
            res = Quat((zAxis.x + xAxis.z)/s, (zAxis.y + yAxis.z)/s, s*0.25f, (xAxis.y - yAxis.x)/s);
        }

        return res.Normalized();
    }

    Quat Quat::FromToRotation(const Vec3F& from, const Vec3F& to)
    {
        // In double the cross product of almost collinear float directions keeps its digits
        Vec3<double> f = from;
        Vec3<double> t = to;
        double lengths = Math::Sqrt(f.SqrLength()*t.SqrLength());
        if (lengths == 0.0)
            return Identity();

        Vec3<double> sn = f.Cross(t);
        double cs = f.Dot(t);

        // lengths + cs loses its digits near the half turn, where sn^2/(lengths - cs) is the same value
        double w = cs > 0.0 ? lengths + cs : sn.SqrLength()/(lengths - cs);
        double length = Math::Sqrt(sn.SqrLength() + w*w);

        if (length == 0.0)
        {
            // Opposite directions: half turn around any perpendicular axis
            Vec3<double> other = Math::Abs(f.x) < Math::Abs(f.y) ? Vec3<double>(1, 0, 0) : Vec3<double>(0, 1, 0);
            Vec3<double> axis = f.Cross(other).Normalized();

            return Quat((float)axis.x, (float)axis.y, (float)axis.z, 0.0f);
        }

        sn /= length;
        return Quat((float)sn.x, (float)sn.y, (float)sn.z, (float)(w/length));
    }

    Quat Quat::LookRotation(const Vec3F& forward, const Vec3F& up /*= Vec3F::YAxis()*/)
    {
        Vec3F zaxis = forward.Normalized();
        Vec3F xaxis = up.Cross(zaxis).Normalized();

        if (xaxis.SqrLength() == 0.0f)
            return FromToRotation(Vec3F::ZAxis(), forward);

        return FromAxes(xaxis, zaxis.Cross(xaxis), zaxis);
    }

    Quat Quat::Slerp(const Quat& a, const Quat& b, float coef)
    {
        Quat end = b;
        float dot = a.Dot(b);

        if (dot < 0.0f)
        {
            dot = -dot;
            end = -b;
        }

        if (dot > 0.9999f)
            return Math::Lerp(a, end, coef).Normalized();

        float angle = Math::ACos(dot);
        float sn = Math::Sin(angle);
        float ca = Math::Sin((1.0f - coef)*angle)/sn;
        float cb = Math::Sin(coef*angle)/sn;

        return a*ca + end*cb;
    }

    Quat Quat::Nlerp(const Quat& a, const Quat& b, float coef)
    {
        Quat end = a.Dot(b) < 0.0f ? -b : b;
        return Math::Lerp(a, end, coef).Normalized();
    }
}
