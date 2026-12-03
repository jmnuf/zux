#ifndef __CIAO_H
#define __CIAO_H

#include "thirdparty/ciao_ca.h"
#include "thirdparty/ciao_vista.h"
#include "thirdparty/ciao_strut.h"

#define ciao_sv_eq(a, b) ciao_sv_eq_sv_ascii_ignore_case((a), (b))
#define svz(zstr) ciao_sv_from_zstr((zstr))

#endif// __CIAO_H

#ifdef CIAO_IMPLEMENTATION

#define CIAO_CAH_IMPLEMENTATION
#define CIAO_VISTA_IMPLEMENTATION
#define CIAO_STRUT_IMPLEMENTATION
#define CIAO_CAH_STDLIB_MEM
#define CIAO_ST_MEM_REALLOC realloc
#define CIAO_ST_MEM_FREE    free

#include "thirdparty/ciao_ca.h"
#include "thirdparty/ciao_vista.h"
#include "thirdparty/ciao_strut.h"

#endif// CIAO_IMPLEMENTATION

