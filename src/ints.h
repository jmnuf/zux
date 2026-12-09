#ifndef __MY_INTS_H
#define __MY_INTS_H

#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include <inttypes.h>

typedef uint8_t  ui8;
typedef int8_t   si8;

typedef uint16_t ui16;
typedef int16_t  si16;

#define SI8_MAX  INT8_MAX
#define UI8_MAX  UINT8_MAX
#define SI16_MAX INT16_MAX
#define SI16_MIN INT16_MIN
#define UI16_MAX UINT16_MAX
#define UI32_MAX UINT32_MAX

typedef uint32_t ui32;
typedef int32_t  si32;

typedef uint64_t ui64;
typedef int64_t  si64;

typedef size_t    uisz;
typedef ptrdiff_t sisz;

#define UI16_Fmt "%"PRIu16
#define SI16_Fmt "%"PRIi16

#endif// __MY_INTS_H
