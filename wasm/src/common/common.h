#pragma once

#include "common/vector.h"
#include <string>
#include <cstdlib>

struct Complex;
struct Camera;
struct Tool;
struct iPointer;
struct Col;

#define Uint32 uint32_t
#define Sint64 int64_t
#define Uint8 uint8_t

double rand_binom(int n = 10);
int rand_count();
#define rand_uni() (((double) rand_count() / (RAND_MAX)))
#define rand_int() (rand_count())
#define rand_pn1() (rand_uni()*2.0 - 1.0)

#ifndef M_PI
    #define M_PI (3.14159265359)
#endif

#define rad(a) (2.*M_PI * (double)(a) / 360.0)
#define deg(a) (360. * (double)(a) / (2.*M_PI))

#define my_max(x, y) (((x) > (y)) ? (x) : (y))
#define my_min(x, y) (((x) < (y)) ? (x) : (y))

template <typename T> int sgn(T val) {
    return (T(0) < val) - (val < T(0));
}

struct NoDebug {
    template <typename T>
    NoDebug const& operator<<(T const&) const { return *this; }
};

#define myDebug NoDebug
#define myDebugS debug_strstr
