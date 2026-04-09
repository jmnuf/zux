#ifndef __MY_INTS_H
#define __MY_INTS_H

#include <stdint.h>
#include <stddef.h>

typedef uint8_t  ui8;
typedef int8_t   si8;
typedef uint8_t  byte_t;

typedef uint16_t ui16;
typedef int16_t  si16;

#define SI16_MAX ( 32767)
#define SI16_MIN (-32768)
#define UI16_MAX 65535

typedef uint32_t ui32;
typedef int32_t  si32;

typedef size_t    uisz;
typedef ptrdiff_t sisz;

#endif// __MY_INTS_H
