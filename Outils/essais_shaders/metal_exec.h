// Imitation EXÉCUTABLE de metal_stdlib (vecteurs clang ext_vector_type) : pour faire tourner les fonctions des shaders
// sur le processeur et en tirer des images d'essai. Couvre ce que GaiaVoyage.metal emploie.
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <type_traits>
typedef unsigned int uint; typedef unsigned char uchar; typedef unsigned short ushort; typedef float half;
#define DEFV(T, N, S) typedef T S __attribute__((ext_vector_type(N)));
DEFV(float,2,float2) DEFV(float,3,float3) DEFV(float,4,float4)
DEFV(int,2,int2) DEFV(int,3,int3) DEFV(int,4,int4)
DEFV(uint,2,uint2) DEFV(uint,3,uint3) DEFV(uint,4,uint4)
typedef float3 packed_float3; typedef float3 half3; typedef float4 half4;
template<class T> struct ncomp { static constexpr int v = 1; typedef T el; };
#define NC(S, N, E) template<> struct ncomp<S> { static constexpr int v = N; typedef E el; };
NC(float2,2,float) NC(float3,3,float) NC(float4,4,float) NC(int2,2,int) NC(int3,3,int) NC(int4,4,int)
NC(uint2,2,uint) NC(uint3,3,uint) NC(uint4,4,uint)
template<class T> inline double comp(const T& a, int i) {      // double : exact pour les entiers de 32 bits
    if constexpr (ncomp<T>::v == 1) return (double)a; else return (double)a[i];
}
template<class E> inline void remplir(E*, int&) {}
template<class E, class A, class... R> inline void remplir(E* o, int& k, A a, R... r) {
    for (int i = 0; i < ncomp<A>::v; i++) o[k++] = (E)comp(a, i);
    remplir(o, k, r...);
}
#define MK(S, N, E) template<class... A> S mk_##S(A... a) { E o[4] = {0, 0, 0, 0}; int k = 0; remplir(o, k, a...); \
    if (k == 1) for (int i = 1; i < N; i++) o[i] = o[0]; S r; for (int i = 0; i < N; i++) r[i] = o[i]; return r; }
MK(float2,2,float) MK(float3,3,float) MK(float4,4,float) MK(int2,2,int) MK(int3,3,int) MK(int4,4,int)
MK(uint2,2,uint) MK(uint3,3,uint) MK(uint4,4,uint)
template<class... A> float3 mk_packed_float3(A... a) { return mk_float3(a...); }
template<class... A> float4 mk_half4(A... a) { return mk_float4(a...); }
template<class... A> float3 mk_half3(A... a) { return mk_float3(a...); }
// application composante par composante ; le type rendu est celui du premier argument vectoriel
template<class T, class F> inline T map1(T x, F f) {
    if constexpr (ncomp<T>::v == 1) return (T)f((float)x);
    else { T r; for (int i = 0; i < ncomp<T>::v; i++) r[i] = f((float)x[i]); return r; }
}
#define F1(nom, expr) template<class T> inline T nom(T x) { return map1(x, [](float v) { return (float)(expr); }); }
F1(exp, std::exp(v)) F1(exp2, std::exp2(v)) F1(log, std::log(v)) F1(log2, std::log2(v)) F1(log10, std::log10(v))
F1(sqrt, std::sqrt(v)) F1(rsqrt, 1.0f / std::sqrt(v)) F1(floor, std::floor(v)) F1(ceil, std::ceil(v))
F1(fabs, std::fabs(v)) F1(sign, (v > 0) - (v < 0)) F1(acos, std::acos(v)) F1(asin, std::asin(v))
F1(atan, std::atan(v)) F1(cos, std::cos(v)) F1(sin, std::sin(v)) F1(tan, std::tan(v)) F1(fract, v - std::floor(v))
F1(round, std::round(v)) F1(saturate, v < 0 ? 0 : (v > 1 ? 1 : v))
inline int abs(int x) { return x < 0 ? -x : x; }
inline float abs(float x) { return std::fabs(x); }
template<class T, class U> inline T max(T a, U b) {
    if constexpr (ncomp<T>::v == 1) return a > (T)b ? a : (T)b;
    else { T r; for (int i = 0; i < ncomp<T>::v; i++) { float y = comp(b, ncomp<U>::v == 1 ? 0 : i); r[i] = a[i] > y ? a[i] : y; } return r; }
}
template<class T, class U> inline T min(T a, U b) {
    if constexpr (ncomp<T>::v == 1) return a < (T)b ? a : (T)b;
    else { T r; for (int i = 0; i < ncomp<T>::v; i++) { float y = comp(b, ncomp<U>::v == 1 ? 0 : i); r[i] = a[i] < y ? a[i] : y; } return r; }
}
template<class T, class U, class V> inline T clamp(T x, U a, V b) { return min(max(x, a), b); }
template<class T, class U, class V> inline T mix(T a, U b, V t) {
    if constexpr (ncomp<T>::v == 1) return a + ((T)b - a) * (T)t;
    else { T r; for (int i = 0; i < ncomp<T>::v; i++) { float bb = comp(b, ncomp<U>::v == 1 ? 0 : i), tt = comp(t, ncomp<V>::v == 1 ? 0 : i);
            r[i] = a[i] + (bb - a[i]) * tt; } return r; }
}
template<class T, class U> inline T powr(T a, U b) {
    if constexpr (ncomp<T>::v == 1) return std::pow((float)a, (float)b);
    else { T r; for (int i = 0; i < ncomp<T>::v; i++) r[i] = std::pow(a[i], comp(b, ncomp<U>::v == 1 ? 0 : i)); return r; }
}
template<class T, class U> inline T pow(T a, U b) { return powr(a, b); }
template<class T, class U> inline T atan2(T a, U b) { return std::atan2((float)a, (float)b); }
template<class T, class U> inline T fmod(T a, U b) { return std::fmod((float)a, (float)b); }
template<class T, class U> inline T step(T e, U x) { return (float)x < (float)e ? 0.0f : 1.0f; }
template<class T, class U, class V> inline V smoothstep(T e0, U e1, V x) {
    float t = ((float)x - (float)e0) / ((float)e1 - (float)e0); t = t < 0 ? 0 : (t > 1 ? 1 : t); return t * t * (3 - 2 * t);
}
template<class T> inline float dot(T a, T b) { float s = 0; for (int i = 0; i < ncomp<T>::v; i++) s += a[i] * b[i]; return s; }
template<class T> inline float length(T a) { if constexpr (ncomp<T>::v == 1) return std::fabs((float)a); else return std::sqrt(dot(a, a)); }
template<class T> inline float distance(T a, T b) { return length(a - b); }
template<class T> inline T normalize(T a) { return a / std::sqrt(dot(a, a)); }
inline float3 cross(float3 a, float3 b) { return mk_float3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
#define M_PI_F 3.14159265f
struct atomic_uint { uint v; }; struct atomic_int { int v; };
enum memory_order { memory_order_relaxed };
inline uint atomic_fetch_add_explicit(atomic_uint* a, uint x, memory_order) { uint o = a->v; a->v += x; return o; }
inline uint atomic_load_explicit(atomic_uint* a, memory_order) { return a->v; }
inline uint atomic_load_explicit(const atomic_uint* a, memory_order) { return a->v; }
inline uint atomic_fetch_max_explicit(atomic_uint* a, uint x, memory_order) { uint o = a->v; if (x > o) a->v = x; return o; }
template<class T> T simd_prefix_exclusive_sum(T) { return 0; } template<class T> T simd_sum(T x) { return x; }
template<class T> T simd_broadcast_first(T x) { return x; } inline bool simd_is_first() { return true; }
struct sampler { template<class... T> constexpr sampler(T...) {} };
namespace filter { enum F { nearest, linear }; } namespace mip_filter { enum F { none, nearest, linear }; }
namespace address { enum A { repeat, clamp_to_edge, clamp_to_zero, mirrored_repeat }; }
namespace s_address { enum A { repeat, clamp_to_edge, clamp_to_zero, mirrored_repeat }; }
namespace t_address { enum A { repeat, clamp_to_edge, clamp_to_zero, mirrored_repeat }; }
namespace r_address { enum A { repeat, clamp_to_edge, clamp_to_zero, mirrored_repeat }; }
struct level_t { float l; }; inline level_t level(float x) { return level_t{x}; }
template<class T> struct texture2d {
    float4 read(uint2) const { return mk_float4(0.0f); } float4 read(uint2, uint) const { return mk_float4(0.0f); }
    float4 sample(sampler, float2) const { return mk_float4(0.0f); } float4 sample(sampler, float2, level_t) const { return mk_float4(0.0f); }
    uint get_width() const { return 1; } uint get_height() const { return 1; }
};
template<class T> struct texture3d { float4 sample(sampler, float3) const { return mk_float4(0.0f); }
                                     float4 sample(sampler, float3, level_t) const { return mk_float4(0.0f); } };
namespace mem_flags { enum mf { mem_none = 0, mem_device = 1, mem_threadgroup = 2 }; }
inline void threadgroup_barrier(mem_flags::mf) {}
struct ushort3 { ushort x, y, z; ushort3() {} ushort3(ushort a, ushort b, ushort c) : x(a), y(b), z(c) {} };
