/*
 * Experimental generic-Clang build profile, not an Apple compiler replacement.
 * Generic Clang lacks XNU's proprietary allocator layout builtins. The profile
 * loses layout-based zone segregation and the pointer/data split. Its build
 * receipt MUST report this. Pointer type assertions remain real type checks.
 * Never include this implicitly in other build profiles.
 */
#ifndef YUKINO_XNU_COMPILER_COMPAT_H
#define YUKINO_XNU_COMPILER_COMPAT_H
#ifndef YUKINO_EXPERIMENTAL_CLANG
#error "this compatibility profile requires an explicit build selection"
#endif
#if !__has_builtin(__builtin_xnu_type_signature)
#define __builtin_xnu_type_signature(T) ""
#define __builtin_xnu_type_summary(T) ((1UL << 0) | (1UL << 2))
#ifdef __cplusplus
template <class T> struct yukino_pointee;
template <class T> struct yukino_pointee<T *> { using type = T; };
#define YUKINO_POINTEE(P) typename yukino_pointee<__typeof__(P)>::type
#define __builtin_xnu_types_compatible(A, B) (__is_same(A, B))
#else
#define YUKINO_POINTEE(P) __typeof__(*(P))
#define __builtin_xnu_types_compatible(A, B) (__builtin_types_compatible_p(A, B))
#endif
#else
#define YUKINO_POINTEE(P) __typeof__(*(P))
#endif
#endif
