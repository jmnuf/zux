#ifndef __CIAO_H
#define __CIAO_H

#include "thirdparty/ciao.h"

#define ciao_sv_eq(a, b) ciao_sv_eq_sv_ascii_ignore_case((a), (b))
#define svz(zstr) ciao_sv_from_zstr((zstr))

#define Vista_Fmt CIAO_SV_Fmt
#define Vista_Arg(v) CIAO_SV_Arg(v)

#endif// __CIAO_H

#ifdef CIAO_IMPLEMENTATION

#define CIAO_IMPLEMENTATION
#define CIAO_MEM_STDLIB

#include "thirdparty/ciao.h"

#endif// CIAO_IMPLEMENTATION

