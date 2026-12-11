#include <core/math.h>
#include <core/log.h>
#include <cmath>

namespace Math {

    f32 Sqrt(f32 x) {
        return std::sqrt(x);
    }

    f32 FastRSqrt(f32 x) {
        if(x <= 0.0f)
            return 0.0f;

        // Conservative first version. Later replace this with
        // SSE rsqrt + Newton-Raphson or another approximation path.
        return 1.0f / Sqrt(x);
    }

    f32 Abs(f32 x) {
        return std::fabs(x);
    }

    i32 Abs(i32 x) {
        // INT32_MIN has no positive representation in i32.
        // Handle that case according to chosen error policy.
        if(x == INT32_MIN)
            return INT32_MIN;

        return x < 0 ? -x : x;
    }

    f32 Floor(f32 x) {
        return std::floor(x);
    }

    f32 Ceil(f32 x) {
        return std::ceil(x);
    }

    f64 Floor(f64 x) {
        return std::floor(x);
    }

    f64 Ceil(f64 x) {
        return std::ceil(x);
    }

    f32 Sin(f32 radians) {
        return std::sin(radians);
    }

    f32 Cos(f32 radians) {
        return std::cos(radians);
    }

    f32 Tan(f32 radians) {
        return std::tan(radians);
    }

    f32 ToRadians(f32 degrees) {
        return degrees * (kPi / 180.0f);
    }

    f32 ToDegrees(f32 radians) {
        return radians * (180.0f / kPi);
    }

    bool IsFinite(f32 x) {
        return std::isfinite(x);
    }
    bool IsFinite(f64 x) {
        return std::isfinite(x);
    }


    // Float2

    Float2 Add(const Float2& a, const Float2& b) {
        return { a.x + b.x, a.y + b.y };
    }

    Float2 Sub(const Float2& a, const Float2& b) {
        return { a.x - b.x, a.y - b.y };
    }

    Float2 Mul(const Float2& v, f32 s) {
        return { v.x * s, v.y * s};
    }

    Float2 Div(const Float2& v, f32 s) {
        return { v.x / s, v.y / s };
    }

    f32 MagnitudeSq(const Float2& v) {
        return v.x * v.x + v.y * v.y;
    }

    f32 Magnitude(const Float2& v) {
        return Sqrt(MagnitudeSq(v));
    }

    Float2 Normalize(const Float2& v) {
        const f32 len = Magnitude(v);
        if(len <= 0.0f) return { 0.0f, 0.0f };
       
        return Div(v, len);
    }

    Float2 FastNormalize(const Float2& v) {
        const f32 lenSq = MagnitudeSq(v);
        if(lenSq <= 0.0f) return { 0.0f, 0.0f };

        return Mul(v, FastRSqrt(lenSq));
    }

    // Float3

    Float3 Add(const Float3& a, const Float3& b) {
        return { a.x + b.x, a.y + b.y, a.z + b.z };
    }

    Float3 Sub(const Float3& a, const Float3& b) {
        return { a.x - b.x, a.y - b.y, a.z - b.z };
    }

    Float3 Mul(const Float3& v, f32 s) {
        return { v.x * s, v.y * s, v.z * s };
    }

    Float3 Div(const Float3& v, f32 s) {
        return { v.x / s, v.y / s, v.z / s };
    }

    f32 Dot(const Float3& a, const Float3& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    Float3 Cross(const Float3& a, const Float3& b) {
        return {
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x };
    }

    f32 MagnitudeSq(const Float3& v) {
        return Dot(v, v);
    }

    f32 Magnitude(const Float3& v) {
        return std::sqrtf(MagnitudeSq(v));
    }

    Float3 Normalize(const Float3& v) {
        const f32 len = Magnitude(v);
        if(len <= 0.0f) return { 0.0f, 0.0f, 0.0f };
        return Div(v, len);
    }

    Float3 FastNormalize(const Float3& v) {
        const f32 lenSq = MagnitudeSq(v);
        if(lenSq <= 0.0f) return { 0.0f, 0.0f, 0.0f };
        return Mul(v, FastRSqrt(lenSq));
    }

    // Float 4
    Float4 Add(const Float4& a, const Float4& b) {
        return { a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w };
    }

    Float4 Sub(const Float4& a, const Float4& b) {
        return { a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w };
    }

    Float4 Mul(const Float4& v, f32 s) {
        return { v.x * s, v.y * s, v.z * s, v.w * s };
    }

    Float4 Div(const Float4& v, f32 s) {
        return { v.x / s, v.y / s, v.z / s, v.w / s };
    }

    f32 MagnitudeSq(const Float4& v) {
        return v.x * v.x + v.y * v.y + v.z * v.z + v.w * v.w;
    }

    f32 Magnitude(const Float4& v) {
        return std::sqrtf(MagnitudeSq(v));
    }

    Float4 Normalize(const Float4& v) {
        const f32 len = Magnitude(v);
        if(len <= 0.0f) return { 0.0f, 0.0f, 0.0f, 0.0f };
        return Div(v, len);
    }

    Float4 FastNormalize(const Float4& v) {
        const f32 lenSq = MagnitudeSq(v);
        if(lenSq <= 0.0f) return { 0.0f, 0.0f, 0.0f, 0.0f };
        return Mul(v, FastRSqrt(lenSq));
    }

    // Matrix 4x4
    Mat4 Mat4Identity() {
        Mat4 r = {};
        r.m[0] = 1.0f;
        r.m[5] = 1.0f;
        r.m[10] = 1.0f;
        r.m[15] = 1.0f;
        return r;
    }

    Mat4 Mat4Transpose(const Mat4& m) {
        Mat4 r = {};
        r.m[0] = m.m[0];
        r.m[1] = m.m[4];
        r.m[2] = m.m[8];
        r.m[3] = m.m[12];

        r.m[4] = m.m[1];
        r.m[5] = m.m[5];
        r.m[6] = m.m[9];
        r.m[7] = m.m[13];

        r.m[8] = m.m[2];
        r.m[9] = m.m[6];
        r.m[10] = m.m[10];
        r.m[11] = m.m[14];

        r.m[12] = m.m[3];
        r.m[13] = m.m[7];
        r.m[14] = m.m[11];
        r.m[15] = m.m[15];
        return r;
    }

    Mat4 Mat4Multiply(const Mat4& a, const Mat4& b) {
        Mat4 r = {};

        for(int row = 0; row < 4; ++row) {
            for(int col = 0; col < 4; ++col) {
                r.m[row * 4 + col] =
                    a.m[row * 4 + 0] * b.m[0 * 4 + col] +
                    a.m[row * 4 + 1] * b.m[1 * 4 + col] +
                    a.m[row * 4 + 2] * b.m[2 * 4 + col] +
                    a.m[row * 4 + 3] * b.m[3 * 4 + col];
            }
        }

        return r;
    }

    Mat4 Mat4Translation(f32 x, f32 y, f32 z) {
        Mat4 r = Mat4Identity();
        r.m[12] = x;
        r.m[13] = y;
        r.m[14] = z;
        return r;
    }

    Mat4 Mat4Scale(f32 x, f32 y, f32 z) {
        Mat4 r = {};
        r.m[0] = x;
        r.m[5] = y;
        r.m[10] = z;
        r.m[15] = 1.0f;
        return r;
    }

    Mat4 Mat4RotationX(f32 radians) {
        const f32 c = Cos(radians);
        const f32 s = Sin(radians);

        Mat4 r = Mat4Identity();
        r.m[5] = c;
        r.m[6] = s;
        r.m[9] = -s;
        r.m[10] = c;
        return r;
    }

    Mat4 Mat4RotationY(f32 radians) {
        const f32 c = Cos(radians);
        const f32 s = Sin(radians);

        Mat4 r = Mat4Identity();
        r.m[0] = c;
        r.m[2] = -s;
        r.m[8] = s;
        r.m[10] = c;
        return r;
    }

    Mat4 Mat4RotationZ(f32 radians) {
        const f32 c = Cos(radians);
        const f32 s = Sin(radians);

        Mat4 r = Mat4Identity();
        r.m[0] = c;
        r.m[1] = s;
        r.m[4] = -s;
        r.m[5] = c;
        return r;
    }

    Mat4 Mat4LookAtRH(const Float3& eye, const Float3& at, const Float3& up) {

        const Float3 forward = eye - at;
        if(MagnitudeSq(forward) <= 0.000001f) {
            CORE_LOG_WARN("LookAtRH: eye and target are identical");
            return Mat4Identity();
        }

        const Float3 zaxis = Normalize(Sub(eye, at));
        const Float3 xaxis = Normalize(Cross(up, zaxis));
        const Float3 yaxis = Cross(zaxis, xaxis);

        Mat4 r = {};
        r.m[0] = xaxis.x; r.m[1] = yaxis.x; r.m[2] = zaxis.x; r.m[3] = 0.0f;
        r.m[4] = xaxis.y; r.m[5] = yaxis.y; r.m[6] = zaxis.y; r.m[7] = 0.0f;
        r.m[8] = xaxis.z; r.m[9] = yaxis.z; r.m[10] = zaxis.z; r.m[11] = 0.0f;
        r.m[12] = -Dot(xaxis, eye);
        r.m[13] = -Dot(yaxis, eye);
        r.m[14] = -Dot(zaxis, eye);
        r.m[15] = 1.0f;
        return r;
    }

    Mat4 Mat4PerspectiveFovRH(
        f32 fovYRadians,
        f32 aspect,
        f32 zNear,
        f32 zFar) {

        Mat4 r = {};
        const f32 yScale = 1.0f / Tan(fovYRadians * 0.5f);
        const f32 xScale = yScale / aspect;

        r.m[0] = xScale;
        r.m[5] = yScale;
        r.m[10] = zFar / (zNear - zFar);
        r.m[11] = -1.0f;
        r.m[14] = (zNear * zFar) / (zNear - zFar);
        return r;
    }

}