#pragma once
// Lightweight drop-in replacement for the subset of MPIR/GMP mpz_* operations
// used by femton's exact-integer Concur triangulation predicates.
// Fixed 640-bit (20 x 32-bit limbs) signed integer on the stack: zero heap allocations,
// zero memory leaks, and portable to WebAssembly (wasm32).

#include <cstdint>
#include <cstddef>
#include <cstring>

struct __mpz_struct {
    static constexpr int N = 20; // 640 bits (max intermediate in femton is ~260 bits)
    uint32_t d[N];
    int sign; // -1, 0, +1
};

typedef __mpz_struct mpz_t[1];
typedef __mpz_struct* mpz_ptr;
typedef const __mpz_struct* mpz_srcptr;

inline void mpz_init(mpz_ptr x) {
    std::memset(x->d, 0, sizeof(x->d));
    x->sign = 0;
}

inline void mpz_init2(mpz_ptr x, size_t) {
    mpz_init(x);
}

inline void mpz_set_si(mpz_ptr x, int64_t v) {
    std::memset(x->d, 0, sizeof(x->d));
    if (v == 0) {
        x->sign = 0;
        return;
    }
    uint64_t mag;
    if (v < 0) {
        x->sign = -1;
        mag = 0ULL - static_cast<uint64_t>(v);
    } else {
        x->sign = 1;
        mag = static_cast<uint64_t>(v);
    }
    x->d[0] = static_cast<uint32_t>(mag & 0xFFFFFFFFULL);
    x->d[1] = static_cast<uint32_t>(mag >> 32);
}

inline void mpz_init_set_si(mpz_ptr x, int64_t v) {
    mpz_set_si(x, v);
}

inline void mpz_set(mpz_ptr rop, mpz_srcptr op) {
    if (rop != op) {
        *rop = *op;
    }
}

inline void mpz_clear(mpz_ptr) {}

template <typename... Args>
inline void mpz_clears(Args...) {}

inline int mpz_sgn(mpz_srcptr x) {
    return x->sign;
}

namespace __mpz_detail {

inline int cmp_abs(const __mpz_struct& a, const __mpz_struct& b) {
    for (int i = __mpz_struct::N - 1; i >= 0; --i) {
        if (a.d[i] != b.d[i]) return (a.d[i] < b.d[i]) ? -1 : 1;
    }
    return 0;
}

inline int top_limb(const __mpz_struct& a) {
    for (int i = __mpz_struct::N - 1; i >= 0; --i) {
        if (a.d[i] != 0) return i;
    }
    return -1;
}

inline __mpz_struct add_abs(const __mpz_struct& a, const __mpz_struct& b) {
    __mpz_struct r;
    uint64_t carry = 0;
    for (int i = 0; i < __mpz_struct::N; ++i) {
        uint64_t s = static_cast<uint64_t>(a.d[i]) + static_cast<uint64_t>(b.d[i]) + carry;
        r.d[i] = static_cast<uint32_t>(s);
        carry = s >> 32;
    }
    r.sign = 1;
    return r;
}

// Precondition: |a| >= |b|
inline __mpz_struct sub_abs(const __mpz_struct& a, const __mpz_struct& b) {
    __mpz_struct r;
    int64_t borrow = 0;
    for (int i = 0; i < __mpz_struct::N; ++i) {
        int64_t diff = static_cast<int64_t>(a.d[i]) - static_cast<int64_t>(b.d[i]) - borrow;
        if (diff < 0) {
            diff += (1LL << 32);
            borrow = 1;
        } else {
            borrow = 0;
        }
        r.d[i] = static_cast<uint32_t>(diff);
    }
    r.sign = 1;
    return r;
}

inline __mpz_struct add_signed(const __mpz_struct& a, const __mpz_struct& b) {
    if (a.sign == 0) return b;
    if (b.sign == 0) return a;
    if (a.sign == b.sign) {
        __mpz_struct r = add_abs(a, b);
        r.sign = a.sign;
        return r;
    }
    int c = cmp_abs(a, b);
    if (c == 0) {
        __mpz_struct z;
        mpz_init(&z);
        return z;
    }
    if (c > 0) {
        __mpz_struct r = sub_abs(a, b);
        r.sign = a.sign;
        return r;
    } else {
        __mpz_struct r = sub_abs(b, a);
        r.sign = b.sign;
        return r;
    }
}

inline __mpz_struct mul_signed(const __mpz_struct& a, const __mpz_struct& b) {
    __mpz_struct r;
    mpz_init(&r);
    if (a.sign == 0 || b.sign == 0) return r;

    int na = top_limb(a);
    int nb = top_limb(b);
    if (na < 0 || nb < 0) return r;

    for (int i = 0; i <= na; ++i) {
        uint64_t ai = a.d[i];
        if (ai == 0) continue;
        uint64_t carry = 0;
        for (int j = 0; j <= nb && (i + j) < __mpz_struct::N; ++j) {
            uint64_t cur = static_cast<uint64_t>(r.d[i + j]) + ai * static_cast<uint64_t>(b.d[j]) + carry;
            r.d[i + j] = static_cast<uint32_t>(cur);
            carry = cur >> 32;
        }
        for (int k = i + nb + 1; carry != 0 && k < __mpz_struct::N; ++k) {
            uint64_t cur = static_cast<uint64_t>(r.d[k]) + carry;
            r.d[k] = static_cast<uint32_t>(cur);
            carry = cur >> 32;
        }
    }
    r.sign = (top_limb(r) < 0) ? 0 : (a.sign * b.sign);
    return r;
}

} // namespace __mpz_detail

inline void mpz_add(mpz_ptr rop, mpz_srcptr op1, mpz_srcptr op2) {
    *rop = __mpz_detail::add_signed(*op1, *op2);
}

inline void mpz_sub(mpz_ptr rop, mpz_srcptr op1, mpz_srcptr op2) {
    __mpz_struct neg_op2 = *op2;
    neg_op2.sign = -neg_op2.sign;
    *rop = __mpz_detail::add_signed(*op1, neg_op2);
}

inline void mpz_mul(mpz_ptr rop, mpz_srcptr op1, mpz_srcptr op2) {
    *rop = __mpz_detail::mul_signed(*op1, *op2);
}

inline void mpz_mul_si(mpz_ptr rop, mpz_srcptr op1, int64_t op2) {
    __mpz_struct b;
    mpz_set_si(&b, op2);
    *rop = __mpz_detail::mul_signed(*op1, b);
}
