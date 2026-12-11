#ifndef CORE_MATH_H_
#define CORE_MATH_H_

#include <core/math_types.h>

namespace Math {

    // -------------------------------------------------------------------------
    // Engine math convention:
    // - Right-handed world/view space
    // - Mat4 stored as row-major float[16]
    // - Use explicit RH/LH suffixes on functions that encode handedness
    // -------------------------------------------------------------------------

    // Constants
    constexpr f32 kPi = 3.14159265358979323846f;
    constexpr f32 kTwoPi = 6.28318530717958647692f;
    constexpr f32 kHalfPi = 1.57079632679489661923f;

#define E_PI 3.14159265358979323846f

    // Scalar helpers
    f32 Sqrt(f32 x);
    f32 FastRSqrt(f32 x);

    f32 Abs(f32 x);
    i32 Abs(i32 x);

    f32 Floor(f32 x);
    f32 Ceil(f32 x);
    f64 Floor(f64 x);
    f64 Ceil(f64 x);

    f32 Sin(f32 radians);
    f32 Cos(f32 radians);
    f32 Tan(f32 radians);

    f32 ToRadians(f32 degrees);
    f32 ToDegrees(f32 radians);

    bool IsFinite(f32 x);
    bool IsFinite(f64 x);

    // Float2
    Float2 Add(const Float2& a, const Float2& b);
    Float2 Sub(const Float2& a, const Float2& b);
    Float2 Mul(const Float2& v, f32 s);
    Float2 Div(const Float2& v, f32 s);

    f32 MagnitudeSq(const Float2& v);
    f32 Magnitude(const Float2& v);
    Float2 Normalize(const Float2& v);
    Float2 FastNormalize(const Float2& v);

    // Float3
    Float3 Add(const Float3& a, const Float3& b);
    Float3 Sub(const Float3& a, const Float3& b);
    Float3 Mul(const Float3& v, f32 s);
    Float3 Div(const Float3& v, f32 s);

    f32 Dot(const Float3& a, const Float3& b);
    Float3 Cross(const Float3& a, const Float3& b);
    f32 MagnitudeSq(const Float3& v);
    f32 Magnitude(const Float3& v);
    Float3 Normalize(const Float3& v);
    Float3 FastNormalize(const Float3& v);

    // Float4
    Float4 Add(const Float4& a, const Float4& b);
    Float4 Sub(const Float4& a, const Float4& b);
    Float4 Mul(const Float4& v, f32 s);
    Float4 Div(const Float4& v, f32 s);

    f32 MagnitudeSq(const Float4& v);
    f32 Magnitude(const Float4& v);
    Float4 Normalize(const Float4& v);
    Float4 FastNormalize(const Float4& v);

    // Matrix 4x4
    Mat4 Mat4Identity();
    Mat4 Mat4Transpose(const Mat4& m);
    Mat4 Mat4Multiply(const Mat4& a, const Mat4& b);

    Mat4 Mat4Translation(f32 x, f32 y, f32 z);
    Mat4 Mat4Scale(f32 x, f32 y, f32 z);
    Mat4 Mat4RotationX(f32 radians);
    Mat4 Mat4RotationY(f32 radians);
    Mat4 Mat4RotationZ(f32 radians);

    Mat4 Mat4LookAtRH(const Float3& eye, const Float3& at, const Float3& up);
    Mat4 Mat4PerspectiveFovRH(f32 fovYRadians, f32 aspect, f32 zNear, f32 zFar);

    // Operator Overloads
    inline Float2 operator+(const Float2& a, const Float2& b) { return Add(a, b); }
    inline Float2 operator-(const Float2& a, const Float2& b) { return Sub(a, b); }
    inline Float2 operator-(const Float2& v) { return { -v.x, -v.y }; }
    inline Float2 operator*(const Float2& v, f32 s) { return Mul(v, s); }
    inline Float2 operator*(f32 s, const Float2& v) { return Mul(v, s); }
    inline Float2 operator/(const Float2& v, f32 s) { return Div(v, s); }

    inline Float2& operator+=(Float2& a, const Float2& b) { a = Add(a, b); return a; }
    inline Float2& operator-=(Float2& a, const Float2& b) { a = Sub(a, b); return a; }
    inline Float2& operator*=(Float2& v, f32 s) { v = Mul(v, s); return v; }
    inline Float2& operator/=(Float2& v, f32 s) { v = Div(v, s); return v; }

    inline Float3 operator+(const Float3& a, const Float3& b) { return Add(a, b); }
    inline Float3 operator-(const Float3& a, const Float3& b) { return Sub(a, b); }
    inline Float3 operator-(const Float3& v) { return { -v.x, -v.y, -v.z }; }
    inline Float3 operator*(const Float3& v, f32 s) { return Mul(v, s); }
    inline Float3 operator*(f32 s, const Float3& v) { return Mul(v, s); }
    inline Float3 operator/(const Float3& v, f32 s) { return Div(v, s); }

    inline Float3& operator+=(Float3& a, const Float3& b) { a = Add(a, b); return a; }
    inline Float3& operator-=(Float3& a, const Float3& b) { a = Sub(a, b); return a; }
    inline Float3& operator*=(Float3& v, f32 s) { v = Mul(v, s); return v; }
    inline Float3& operator/=(Float3& v, f32 s) { v = Div(v, s); return v; }

    inline Float4 operator+(const Float4& a, const Float4& b) { return Add(a, b); }
    inline Float4 operator-(const Float4& a, const Float4& b) { return Sub(a, b); }
    inline Float4 operator-(const Float4& v) { return { -v.x, -v.y, -v.z, -v.w }; }
    inline Float4 operator*(const Float4& v, f32 s) { return Mul(v, s); }
    inline Float4 operator*(f32 s, const Float4& v) { return Mul(v, s); }
    inline Float4 operator/(const Float4& v, f32 s) { return Div(v, s); }

    inline Float4& operator+=(Float4& a, const Float4& b) { a = Add(a, b); return a; }
    inline Float4& operator-=(Float4& a, const Float4& b) { a = Sub(a, b); return a; }
    inline Float4& operator*=(Float4& v, f32 s) { v = Mul(v, s); return v; }
    inline Float4& operator/=(Float4& v, f32 s) { v = Div(v, s); return v; }

    inline Mat4 operator*(const Mat4& a, const Mat4& b) { return Mat4Multiply(a, b); }
    inline Mat4& operator*=(Mat4& a, const Mat4& b) { a = Mat4Multiply(a, b); return a; }

}

#endif