/* The experimental allocator fallback must retain real pointer type checks. */
#include "../linux/compiler-compat.h"

struct first { int value; };
struct second { int value; };
typedef struct first first_type;
typedef struct second second_type;

_Static_assert(__builtin_xnu_types_compatible(first_type, first_type), "same type");
_Static_assert(!__builtin_xnu_types_compatible(first_type, second_type), "distinct structures");
_Static_assert(__builtin_xnu_types_compatible(YUKINO_POINTEE((void *)0), void), "void pointer");
_Static_assert(__builtin_xnu_types_compatible(YUKINO_POINTEE((first_type *)0), first_type), "typed pointer");

#ifdef YUKINO_EXPECT_TYPE_MISMATCH
_Static_assert(__builtin_xnu_types_compatible(first_type, second_type), "must reject mismatched types");
#endif
