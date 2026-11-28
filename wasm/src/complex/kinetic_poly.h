#pragma once
// Exact arbitrary-precision integer arithmetic, univariate integer polynomials (degree <= 4),
// and exact root isolation & comparison via Bernstein subdivision + polynomial GCD.
// Used for analytic Kinetic Delaunay (quartic InCircle) and Hybrid (quartic + quadratic) modes.

#include <cstdint>
#include <vector>
#include <algorithm>
#include <cmath>
#include <utility>

namespace kinetic {

// ---------------------------------------------------------------------------
// Exact signed arbitrary-precision integer (little-endian 32-bit limbs)
// ---------------------------------------------------------------------------
struct BigInt {
    std::vector<uint32_t> d;
    int sign = 0; // -1, 0, +1

    BigInt() = default;

    BigInt(int64_t v) {
        if (v == 0) return;
        uint64_t mag;
        if (v < 0) {
            sign = -1;
            mag = 0ULL - static_cast<uint64_t>(v);
        } else {
            sign = 1;
            mag = static_cast<uint64_t>(v);
        }
        d.push_back(static_cast<uint32_t>(mag & 0xFFFFFFFFULL));
        uint32_t hi = static_cast<uint32_t>(mag >> 32);
        if (hi) d.push_back(hi);
    }

    static BigInt from_u64(uint64_t mag) {
        BigInt r;
        if (mag == 0) return r;
        r.sign = 1;
        r.d.push_back(static_cast<uint32_t>(mag & 0xFFFFFFFFULL));
        uint32_t hi = static_cast<uint32_t>(mag >> 32);
        if (hi) r.d.push_back(hi);
        return r;
    }

    void trim() {
        while (!d.empty() && d.back() == 0) d.pop_back();
        if (d.empty()) sign = 0;
    }

    bool is_zero() const { return sign == 0; }
    int sgn() const { return sign; }

    BigInt operator-() const {
        BigInt r = *this;
        r.sign = -r.sign;
        return r;
    }

    BigInt abs() const {
        BigInt r = *this;
        if (r.sign < 0) r.sign = 1;
        return r;
    }

    static int cmp_abs(const BigInt& a, const BigInt& b) {
        if (a.d.size() != b.d.size()) return (a.d.size() < b.d.size()) ? -1 : 1;
        for (int i = (int)a.d.size() - 1; i >= 0; --i) {
            if (a.d[i] != b.d[i]) return (a.d[i] < b.d[i]) ? -1 : 1;
        }
        return 0;
    }

    static int cmp(const BigInt& a, const BigInt& b) {
        if (a.sign != b.sign) return (a.sign < b.sign) ? -1 : 1;
        if (a.sign == 0) return 0;
        return a.sign * cmp_abs(a, b);
    }

    bool operator==(const BigInt& o) const { return cmp(*this, o) == 0; }
    bool operator!=(const BigInt& o) const { return cmp(*this, o) != 0; }
    bool operator<(const BigInt& o) const { return cmp(*this, o) < 0; }
    bool operator<=(const BigInt& o) const { return cmp(*this, o) <= 0; }
    bool operator>(const BigInt& o) const { return cmp(*this, o) > 0; }
    bool operator>=(const BigInt& o) const { return cmp(*this, o) >= 0; }

    static BigInt add_abs(const BigInt& a, const BigInt& b) {
        BigInt r;
        size_t n = std::max(a.d.size(), b.d.size());
        r.d.resize(n + 1, 0);
        uint64_t carry = 0;
        for (size_t i = 0; i < n; ++i) {
            uint64_t av = (i < a.d.size()) ? a.d[i] : 0;
            uint64_t bv = (i < b.d.size()) ? b.d[i] : 0;
            uint64_t s = av + bv + carry;
            r.d[i] = static_cast<uint32_t>(s);
            carry = s >> 32;
        }
        r.d[n] = static_cast<uint32_t>(carry);
        r.sign = 1;
        r.trim();
        return r;
    }

    // Precondition: |a| >= |b|
    static BigInt sub_abs(const BigInt& a, const BigInt& b) {
        BigInt r;
        r.d.resize(a.d.size(), 0);
        int64_t borrow = 0;
        for (size_t i = 0; i < a.d.size(); ++i) {
            int64_t av = static_cast<int64_t>(a.d[i]);
            int64_t bv = (i < b.d.size()) ? static_cast<int64_t>(b.d[i]) : 0;
            int64_t diff = av - bv - borrow;
            if (diff < 0) {
                diff += (1LL << 32);
                borrow = 1;
            } else {
                borrow = 0;
            }
            r.d[i] = static_cast<uint32_t>(diff);
        }
        r.sign = 1;
        r.trim();
        return r;
    }

    BigInt operator+(const BigInt& b) const {
        if (sign == 0) return b;
        if (b.sign == 0) return *this;
        if (sign == b.sign) {
            BigInt r = add_abs(*this, b);
            r.sign = sign;
            return r;
        }
        int c = cmp_abs(*this, b);
        if (c == 0) return BigInt();
        if (c > 0) {
            BigInt r = sub_abs(*this, b);
            r.sign = sign;
            return r;
        } else {
            BigInt r = sub_abs(b, *this);
            r.sign = b.sign;
            return r;
        }
    }

    BigInt operator-(const BigInt& b) const {
        return *this + (-b);
    }

    BigInt operator*(const BigInt& b) const {
        if (sign == 0 || b.sign == 0) return BigInt();
        BigInt r;
        r.d.assign(d.size() + b.d.size(), 0);
        for (size_t i = 0; i < d.size(); ++i) {
            uint64_t ai = d[i];
            if (ai == 0) continue;
            uint64_t carry = 0;
            for (size_t j = 0; j < b.d.size(); ++j) {
                uint64_t cur = static_cast<uint64_t>(r.d[i + j]) + ai * static_cast<uint64_t>(b.d[j]) + carry;
                r.d[i + j] = static_cast<uint32_t>(cur);
                carry = cur >> 32;
            }
            size_t k = i + b.d.size();
            while (carry) {
                uint64_t cur = static_cast<uint64_t>(r.d[k]) + carry;
                r.d[k] = static_cast<uint32_t>(cur);
                carry = cur >> 32;
                ++k;
            }
        }
        r.sign = sign * b.sign;
        r.trim();
        return r;
    }

    BigInt& operator+=(const BigInt& b) { *this = *this + b; return *this; }
    BigInt& operator-=(const BigInt& b) { *this = *this - b; return *this; }
    BigInt& operator*=(const BigInt& b) { *this = *this * b; return *this; }

    int bit_length() const {
        if (sign == 0) return 0;
        uint32_t top = d.back();
        int bits = (int)(d.size() - 1) * 32;
        while (top) {
            top >>= 1;
            ++bits;
        }
        return bits;
    }

    int ctz() const {
        if (sign == 0) return 0;
        int zeros = 0;
        for (uint32_t w : d) {
            if (w == 0) {
                zeros += 32;
            } else {
                while ((w & 1u) == 0) {
                    w >>= 1;
                    ++zeros;
                }
                break;
            }
        }
        return zeros;
    }

    bool test_bit(int pos) const {
        size_t idx = (size_t)(pos >> 5);
        if (idx >= d.size()) return false;
        return ((d[idx] >> (pos & 31)) & 1u) != 0;
    }

    void set_bit(int pos) {
        size_t idx = (size_t)(pos >> 5);
        if (idx >= d.size()) d.resize(idx + 1, 0);
        d[idx] |= (1u << (pos & 31));
        if (sign == 0) sign = 1;
    }

    BigInt operator<<(int shift) const {
        if (sign == 0 || shift <= 0) return *this;
        int limb_shift = shift >> 5;
        int bit_shift = shift & 31;
        BigInt r;
        r.sign = sign;
        r.d.assign(d.size() + limb_shift + (bit_shift ? 1 : 0), 0);
        if (bit_shift == 0) {
            for (size_t i = 0; i < d.size(); ++i) r.d[i + limb_shift] = d[i];
        } else {
            uint64_t carry = 0;
            for (size_t i = 0; i < d.size(); ++i) {
                uint64_t v = (static_cast<uint64_t>(d[i]) << bit_shift) | carry;
                r.d[i + limb_shift] = static_cast<uint32_t>(v);
                carry = v >> 32;
            }
            r.d[d.size() + limb_shift] = static_cast<uint32_t>(carry);
        }
        r.trim();
        return r;
    }

    BigInt operator>>(int shift) const {
        if (sign == 0 || shift <= 0) return *this;
        int limb_shift = shift >> 5;
        int bit_shift = shift & 31;
        if ((size_t)limb_shift >= d.size()) return BigInt();
        BigInt r;
        r.sign = sign;
        size_t new_n = d.size() - limb_shift;
        r.d.assign(new_n, 0);
        if (bit_shift == 0) {
            for (size_t i = 0; i < new_n; ++i) r.d[i] = d[i + limb_shift];
        } else {
            for (size_t i = 0; i < new_n; ++i) {
                uint32_t lo = d[i + limb_shift] >> bit_shift;
                uint32_t hi = (i + limb_shift + 1 < d.size()) ? (d[i + limb_shift + 1] << (32 - bit_shift)) : 0;
                r.d[i] = lo | hi;
            }
        }
        r.trim();
        return r;
    }

    static std::pair<BigInt, BigInt> divmod_abs(const BigInt& a, const BigInt& b) {
        if (cmp_abs(a, b) < 0) return { BigInt(), a.abs() };
        BigInt q;
        BigInt rem;
        BigInt b_abs = b.abs();
        int nbits = a.bit_length();
        for (int i = nbits - 1; i >= 0; --i) {
            rem = rem << 1;
            if (a.test_bit(i)) {
                if (rem.sign == 0) {
                    rem.sign = 1;
                    rem.d.push_back(1);
                } else {
                    rem.d[0] |= 1u;
                }
            }
            if (cmp_abs(rem, b_abs) >= 0) {
                rem = sub_abs(rem, b_abs);
                q.set_bit(i);
            }
        }
        q.trim();
        rem.trim();
        return { q, rem };
    }

    BigInt operator/(const BigInt& b) const {
        if (sign == 0) return BigInt();
        auto qr = divmod_abs(*this, b);
        if (qr.first.sign != 0) qr.first.sign = sign * b.sign;
        return qr.first;
    }

    static BigInt gcd(BigInt a, BigInt b) {
        a = a.abs();
        b = b.abs();
        if (a.is_zero()) return b;
        if (b.is_zero()) return a;
        int az = a.ctz();
        int bz = b.ctz();
        int shift = std::min(az, bz);
        a = a >> az;
        b = b >> bz;
        while (true) {
            int c = cmp_abs(a, b);
            if (c == 0) break;
            if (c > 0) {
                a = sub_abs(a, b);
                a = a >> a.ctz();
            } else {
                b = sub_abs(b, a);
                b = b >> b.ctz();
            }
        }
        return a << shift;
    }

    double to_double() const {
        if (sign == 0) return 0.0;
        double v = 0.0;
        for (int i = (int)d.size() - 1; i >= 0; --i) {
            v = v * 4294967296.0 + static_cast<double>(d[i]);
        }
        return sign < 0 ? -v : v;
    }
};

// ---------------------------------------------------------------------------
// Exact dyadic rational: num / 2^exp  (exp >= 0)
// ---------------------------------------------------------------------------
struct Dyadic {
    BigInt num;
    int exp = 0;

    Dyadic() : num(0), exp(0) {}
    Dyadic(int64_t n, int e = 0) : num(n), exp(e) { normalize(); }
    Dyadic(const BigInt& n, int e) : num(n), exp(e) { normalize(); }

    void normalize() {
        if (num.is_zero()) {
            exp = 0;
            return;
        }
        if (exp > 0) {
            int tz = num.ctz();
            int s = std::min(tz, exp);
            if (s > 0) {
                num = num >> s;
                exp -= s;
            }
        }
    }

    static int cmp(const Dyadic& a, const Dyadic& b) {
        if (a.exp == b.exp) return BigInt::cmp(a.num, b.num);
        if (a.exp < b.exp) return BigInt::cmp(a.num << (b.exp - a.exp), b.num);
        return BigInt::cmp(a.num, b.num << (a.exp - b.exp));
    }

    bool operator==(const Dyadic& o) const { return cmp(*this, o) == 0; }
    bool operator!=(const Dyadic& o) const { return cmp(*this, o) != 0; }
    bool operator<(const Dyadic& o) const { return cmp(*this, o) < 0; }
    bool operator<=(const Dyadic& o) const { return cmp(*this, o) <= 0; }
    bool operator>(const Dyadic& o) const { return cmp(*this, o) > 0; }
    bool operator>=(const Dyadic& o) const { return cmp(*this, o) >= 0; }

    static Dyadic midpoint(const Dyadic& a, const Dyadic& b) {
        int e = std::max(a.exp, b.exp);
        BigInt an = (a.exp < e) ? (a.num << (e - a.exp)) : a.num;
        BigInt bn = (b.exp < e) ? (b.num << (e - b.exp)) : b.num;
        return Dyadic(an + bn, e + 1);
    }

    double to_double() const {
        return std::ldexp(num.to_double(), -exp);
    }
};

// ---------------------------------------------------------------------------
// Exact univariate integer polynomial P(t) = sum_{i=0..deg} c[i] * t^i
// ---------------------------------------------------------------------------
struct ExactPoly {
    std::vector<BigInt> c;

    ExactPoly() = default;
    explicit ExactPoly(std::vector<BigInt> coeffs) : c(std::move(coeffs)) { trim(); }

    void trim() {
        while (!c.empty() && c.back().is_zero()) c.pop_back();
    }

    int degree() const { return (int)c.size() - 1; }
    bool is_zero() const { return c.empty(); }
    const BigInt& lead() const { return c.back(); }

    ExactPoly primitive() const {
        if (c.empty()) return ExactPoly();
        BigInt g(0);
        for (const auto& ci : c) {
            if (!ci.is_zero()) {
                g = g.is_zero() ? ci.abs() : BigInt::gcd(g, ci);
                if (g == BigInt(1)) break;
            }
        }
        ExactPoly r = *this;
        if (!g.is_zero() && g != BigInt(1)) {
            for (auto& ci : r.c) ci = ci / g;
        }
        return r;
    }

    ExactPoly canonical() const {
        ExactPoly r = primitive();
        if (!r.c.empty() && r.c.back().sgn() < 0) {
            for (auto& ci : r.c) ci = -ci;
        }
        return r;
    }

    ExactPoly deriv() const {
        if (degree() <= 0) return ExactPoly();
        std::vector<BigInt> dc(c.size() - 1);
        for (size_t i = 1; i < c.size(); ++i) {
            dc[i - 1] = c[i] * BigInt((int64_t)i);
        }
        return ExactPoly(std::move(dc));
    }

    // Exact sign of P(x.num / 2^x.exp)
    int eval_sign(const Dyadic& x) const {
        int d = degree();
        if (d < 0) return 0;
        if (d == 0) return c[0].sgn();
        if (x.num.is_zero()) return c[0].sgn();
        BigInt acc = c[d];
        for (int i = d - 1; i >= 0; --i) {
            acc = acc * x.num + (c[i] << ((d - i) * x.exp));
        }
        return acc.sgn();
    }

    double eval_double(double t) const {
        int d = degree();
        if (d < 0) return 0.0;
        double acc = c[d].to_double();
        for (int i = d - 1; i >= 0; --i) {
            acc = acc * t + c[i].to_double();
        }
        return acc;
    }

    // Pseudo-division: returns {Q, R} such that lc(B)^k * A = Q * B + R, deg(R) < deg(B)
    static std::pair<ExactPoly, ExactPoly> pseudo_divmod(const ExactPoly& A, const ExactPoly& B) {
        ExactPoly R = A;
        int dB = B.degree();
        if (dB < 0) return { ExactPoly(), ExactPoly() };
        if (R.degree() < dB) return { ExactPoly(), R };

        BigInt lcB = B.lead();
        std::vector<BigInt> Q(R.degree() - dB + 1);
        while (R.degree() >= dB) {
            int shift = R.degree() - dB;
            BigInt lcR = R.lead();
            for (auto& qi : Q) qi *= lcB;
            Q[shift] += lcR;

            for (auto& ri : R.c) ri *= lcB;
            for (int i = 0; i <= dB; ++i) {
                R.c[i + shift] -= lcR * B.c[i];
            }
            R.trim();
        }
        return { ExactPoly(std::move(Q)), R };
    }

    static ExactPoly gcd(ExactPoly A, ExactPoly B) {
        A = A.canonical();
        B = B.canonical();
        if (A.is_zero()) return B;
        if (B.is_zero()) return A;
        while (!B.is_zero()) {
            if (B.degree() == 0) return ExactPoly({ BigInt(1) });
            auto qr = pseudo_divmod(A, B);
            A = std::move(B);
            B = qr.second.canonical();
        }
        return A.canonical();
    }

    // Exact polynomial division when B divides A (returns canonical/primitive quotient)
    static ExactPoly exact_div(const ExactPoly& A, const ExactPoly& B) {
        auto qr = pseudo_divmod(A, B);
        return qr.first.primitive();
    }

    // Square-free part with positive leading coefficient
    ExactPoly square_free() const {
        if (degree() <= 0) return ExactPoly();
        if (degree() == 1) return canonical();
        ExactPoly p = canonical();
        ExactPoly g = gcd(p, p.deriv());
        if (g.degree() <= 0) return p;
        return exact_div(p, g).canonical();
    }

    // Divide out factor t (assumes c[0] == 0)
    ExactPoly div_by_t() const {
        if (c.size() <= 1) return ExactPoly();
        return ExactPoly(std::vector<BigInt>(c.begin() + 1, c.end()));
    }

    // Divide out factor (t - 1) (assumes P(1) == 0)
    ExactPoly div_by_t_minus_1() const {
        int d = degree();
        if (d <= 0) return ExactPoly();
        std::vector<BigInt> q(d);
        BigInt acc = c[d];
        q[d - 1] = acc;
        for (int i = d - 1; i >= 1; --i) {
            acc = acc + c[i];
            q[i - 1] = acc;
        }
        return ExactPoly(std::move(q));
    }

    // Build quadratic f(t) = A*t^2 + B*t + C from int64 coefficients
    static ExactPoly from_quad(int64_t A, int64_t B, int64_t C) {
        return ExactPoly({ BigInt(C), BigInt(B), BigInt(A) });
    }

    // Product of two polynomials
    ExactPoly operator*(const ExactPoly& o) const {
        if (is_zero() || o.is_zero()) return ExactPoly();
        std::vector<BigInt> res(c.size() + o.c.size() - 1);
        for (size_t i = 0; i < c.size(); ++i) {
            if (c[i].is_zero()) continue;
            for (size_t j = 0; j < o.c.size(); ++j) {
                if (o.c[j].is_zero()) continue;
                res[i + j] += c[i] * o.c[j];
            }
        }
        return ExactPoly(std::move(res));
    }

    ExactPoly operator+(const ExactPoly& o) const {
        size_t n = std::max(c.size(), o.c.size());
        std::vector<BigInt> res(n);
        for (size_t i = 0; i < n; ++i) {
            if (i < c.size()) res[i] += c[i];
            if (i < o.c.size()) res[i] += o.c[i];
        }
        return ExactPoly(std::move(res));
    }

    ExactPoly operator-(const ExactPoly& o) const {
        size_t n = std::max(c.size(), o.c.size());
        std::vector<BigInt> res(n);
        for (size_t i = 0; i < n; ++i) {
            if (i < c.size()) res[i] += c[i];
            if (i < o.c.size()) res[i] -= o.c[i];
        }
        return ExactPoly(std::move(res));
    }
};

// ---------------------------------------------------------------------------
// Bernstein basis helpers on [0, 1] for degree d in {1, 2, 3, 4}
// ---------------------------------------------------------------------------
inline std::vector<BigInt> to_bernstein_unit(const ExactPoly& p) {
    int d = p.degree();
    std::vector<BigInt> b(d + 1);
    const auto& c = p.c;
    if (d == 1) {
        b[0] = c[0];
        b[1] = c[0] + c[1];
    } else if (d == 2) {
        b[0] = c[0] << 1;
        b[1] = (c[0] << 1) + c[1];
        b[2] = (c[0] + c[1] + c[2]) << 1;
    } else if (d == 3) {
        BigInt c0_3 = c[0] * BigInt(3);
        b[0] = c0_3;
        b[1] = c0_3 + c[1];
        b[2] = c0_3 + (c[1] << 1) + c[2];
        b[3] = (c[0] + c[1] + c[2] + c[3]) * BigInt(3);
    } else if (d == 4) {
        BigInt c0_12 = c[0] * BigInt(12);
        BigInt c1_3  = c[1] * BigInt(3);
        BigInt c2_2  = c[2] << 1;
        BigInt c3_3  = c[3] * BigInt(3);
        b[0] = c0_12;
        b[1] = c0_12 + c1_3;
        b[2] = c0_12 + (c1_3 << 1) + c2_2;
        b[3] = c0_12 + c1_3 * BigInt(3) + c2_2 * BigInt(3) + c3_3;
        b[4] = (c[0] + c[1] + c[2] + c[3] + c[4]) * BigInt(12);
    }
    return b;
}

inline void normalize_bernstein(std::vector<BigInt>& b) {
    int min_tz = -1;
    for (const auto& v : b) {
        if (v.is_zero()) continue;
        int tz = v.ctz();
        if (min_tz < 0 || tz < min_tz) min_tz = tz;
        if (min_tz == 0) return;
    }
    if (min_tz > 0) {
        for (auto& v : b) v = v >> min_tz;
    }
}

inline int sign_variations(const std::vector<BigInt>& b) {
    int prev = 0;
    int changes = 0;
    for (const auto& v : b) {
        int s = v.sgn();
        if (s == 0) continue;
        if (prev != 0 && s != prev) ++changes;
        prev = s;
    }
    return changes;
}

inline void split_bernstein(
    const std::vector<BigInt>& b,
    std::vector<BigInt>& left,
    std::vector<BigInt>& right,
    int& mid_sgn
) {
    int d = (int)b.size() - 1;
    std::vector<std::vector<BigInt>> tri(d + 1);
    tri[0] = b;
    for (int r = 1; r <= d; ++r) {
        tri[r].resize(d - r + 1);
        for (int j = 0; j <= d - r; ++j) {
            tri[r][j] = tri[r - 1][j] + tri[r - 1][j + 1];
        }
    }
    mid_sgn = tri[d][0].sgn();
    left.resize(d + 1);
    right.resize(d + 1);
    for (int r = 0; r <= d; ++r) {
        left[r] = tri[r][0] << (d - r);
        right[r] = tri[d - r][r] << r;
    }
    normalize_bernstein(left);
    normalize_bernstein(right);
}

// ---------------------------------------------------------------------------
// Exact isolated root of a square-free polynomial on [0, 1]
// Represented either as an exact dyadic rational (exact == true, value = k / 2^exp)
// or as an open dyadic interval (k / 2^exp, (k + 1) / 2^exp) where poly changes sign
// exactly once and has Bernstein representation b with sign_variations(b) == 1.
// ---------------------------------------------------------------------------
struct ExactRoot {
    ExactPoly poly; // square-free polynomial (empty if exact dyadic constant like t=0 or t=1)
    mutable BigInt k;
    mutable int exp = 0;
    mutable std::vector<BigInt> b;
    mutable bool exact = true;
    mutable double approx = 0.0;

    static ExactRoot from_dyadic(const Dyadic& d) {
        ExactRoot r;
        r.k = d.num;
        r.exp = d.exp;
        r.exact = true;
        r.approx = d.to_double();
        return r;
    }

    static ExactRoot zero() { return from_dyadic(Dyadic(0, 0)); }
    static ExactRoot one()  { return from_dyadic(Dyadic(1, 0)); }

    Dyadic lo() const { return Dyadic(k, exp); }
    Dyadic hi() const { return exact ? Dyadic(k, exp) : Dyadic(k + BigInt(1), exp); }

    void refine_once() const {
        if (exact) return;
        std::vector<BigInt> left, right;
        int mid_sgn = 0;
        split_bernstein(b, left, right, mid_sgn);
        BigInt k2 = k << 1;
        if (mid_sgn == 0) {
            k = k2 + BigInt(1);
            exp += 1;
            exact = true;
            b.clear();
            approx = lo().to_double();
            return;
        }
        int lo_sgn = b.front().sgn();
        if (lo_sgn * mid_sgn < 0) {
            k = k2;
            b = std::move(left);
        } else {
            k = k2 + BigInt(1);
            b = std::move(right);
        }
        exp += 1;
        approx = std::ldexp(k.to_double() + 0.5, -exp);
    }

    // Compare an exact dyadic point against this root: returns -1 if pt < root, 0 if ==, +1 if pt > root
    int compare_dyadic(const Dyadic& pt) const {
        if (exact) return Dyadic::cmp(pt, lo());
        int c_lo = Dyadic::cmp(pt, lo());
        if (c_lo <= 0) return -1; // pt <= lo < root
        int c_hi = Dyadic::cmp(pt, hi());
        if (c_hi >= 0) return 1;  // pt >= hi > root
        int sm = poly.eval_sign(pt);
        if (sm == 0) return 0;
        int slo = b.front().sgn();
        // If sign at pt matches sign at lo, root is in (pt, hi) => pt < root
        return (sm == slo) ? -1 : 1;
    }

    // Exact three-way comparison: -1 if a < b, 0 if a == b, +1 if a > b
    static int compare(const ExactRoot& a, const ExactRoot& b) {
        if (a.exact) return b.compare_dyadic(a.lo());
        if (b.exact) return -a.compare_dyadic(b.lo());

        if (a.hi() <= b.lo()) return -1;
        if (b.hi() <= a.lo()) return 1;

        int steps = 0;
        bool gcd_checked = false;
        while (steps < 256) {
            if (a.exact) return b.compare_dyadic(a.lo());
            if (b.exact) return -a.compare_dyadic(b.lo());
            if (a.hi() <= b.lo()) return -1;
            if (b.hi() <= a.lo()) return 1;

            // After 16 refinements while still overlapping, test exact algebraic equality via square-free polynomial GCD
            if (!gcd_checked && steps >= 16) {
                gcd_checked = true;
                ExactPoly g = ExactPoly::gcd(a.poly, b.poly).square_free();
                if (g.degree() >= 1) {
                    Dyadic L = (a.lo() > b.lo()) ? a.lo() : b.lo();
                    Dyadic R = (a.hi() < b.hi()) ? a.hi() : b.hi();
                    int sL = g.eval_sign(L);
                    int sR = g.eval_sign(R);
                    if (sL == 0 || sR == 0 || (sL * sR < 0)) {
                        return 0;
                    }
                }
            }

            if (a.exp <= b.exp) a.refine_once();
            else b.refine_once();
            ++steps;
        }
        return 0;
    }
};

// ---------------------------------------------------------------------------
// Isolate all real roots of poly in [0, 1] in strictly ascending order
// ---------------------------------------------------------------------------
inline void isolate_open_unit(
    const ExactPoly& sf,
    const std::vector<BigInt>& b,
    const BigInt& k,
    int exp,
    std::vector<ExactRoot>& out
) {
    if (exp >= 120) return;
    int v = sign_variations(b);
    if (v == 0) return;

    if (v == 1 && b.front().sgn() != 0 && b.back().sgn() != 0 && (b.front().sgn() * b.back().sgn() < 0)) {
        ExactRoot r;
        r.poly = sf;
        r.k = k;
        r.exp = exp;
        r.b = b;
        r.exact = false;
        r.approx = std::ldexp(k.to_double() + 0.5, -exp);
        out.push_back(std::move(r));
        return;
    }

    std::vector<BigInt> left, right;
    int mid_sgn = 0;
    split_bernstein(b, left, right, mid_sgn);
    BigInt k2 = k << 1;

    isolate_open_unit(sf, left, k2, exp + 1, out);
    if (mid_sgn == 0) {
        ExactRoot r;
        r.poly = sf;
        r.k = k2 + BigInt(1);
        r.exp = exp + 1;
        r.exact = true;
        r.approx = r.lo().to_double();
        out.push_back(std::move(r));
    }
    isolate_open_unit(sf, right, k2 + BigInt(1), exp + 1, out);
}

inline std::vector<ExactRoot> isolate_roots_unit(const ExactPoly& p) {
    std::vector<ExactRoot> roots;
    int d = p.degree();
    if (d <= 0) return roots;

    // Fast path for degree 1 (no GCD / square-free needed)
    if (d == 1) {
        ExactPoly sf = p.canonical();
        if (sf.c[0].is_zero()) {
            roots.push_back(ExactRoot::zero());
            return roots;
        }
        BigInt neg_c0 = -sf.c[0];
        if (neg_c0 == sf.c[1]) {
            roots.push_back(ExactRoot::one());
            return roots;
        }
        if (neg_c0.sgn() > 0 && neg_c0 < sf.c[1]) {
            auto b = to_bernstein_unit(sf);
            normalize_bernstein(b);
            ExactRoot r;
            r.poly = std::move(sf);
            r.k = BigInt(0);
            r.exp = 0;
            r.b = std::move(b);
            r.exact = false;
            r.approx = neg_c0.to_double() / r.poly.c[1].to_double();
            roots.push_back(std::move(r));
        }
        return roots;
    }

    // Exact Bernstein fast path BEFORE square_free() / polynomial GCD:
    // If sign_variations(b) == 0 and endpoints are non-zero => strictly 0 roots in [0, 1].
    // If sign_variations(b) == 1 and endpoints have opposite signs => strictly 1 simple root in (0, 1).
    {
        auto b = to_bernstein_unit(p);
        int s0 = b.front().sgn();
        int sd = b.back().sgn();
        if (s0 != 0 && sd != 0) {
            int v = sign_variations(b);
            if (v == 0) {
                return roots; // Strictly non-zero on all of [0, 1]
            }
            if (v == 1 && s0 * sd < 0) {
                normalize_bernstein(b);
                ExactRoot r;
                r.poly = p;
                r.k = BigInt(0);
                r.exp = 0;
                r.b = std::move(b);
                r.exact = false;
                r.approx = 0.5;
                // Do 4 quick cheap refinements so approx is reasonable for color/ordering
                for (int i = 0; i < 4 && !r.exact; ++i) r.refine_once();
                roots.push_back(std::move(r));
                return roots;
            }
        }
    }

    ExactPoly sf = p.square_free();
    if (sf.degree() <= 0) return roots;

    bool has_zero = (sf.eval_sign(Dyadic(0, 0)) == 0);
    if (has_zero) {
        roots.push_back(ExactRoot::zero());
        sf = sf.div_by_t().canonical();
    }

    bool has_one = (sf.degree() >= 1 && sf.eval_sign(Dyadic(1, 0)) == 0);
    if (has_one) {
        sf = sf.div_by_t_minus_1().canonical();
    }

    if (sf.degree() == 1) {
        BigInt neg_c0 = -sf.c[0];
        if (neg_c0.sgn() > 0 && neg_c0 < sf.c[1]) {
            auto b = to_bernstein_unit(sf);
            normalize_bernstein(b);
            ExactRoot r;
            r.poly = sf;
            r.k = BigInt(0);
            r.exp = 0;
            r.b = std::move(b);
            r.exact = false;
            r.approx = neg_c0.to_double() / sf.c[1].to_double();
            roots.push_back(std::move(r));
        }
    } else if (sf.degree() >= 2) {
        auto b = to_bernstein_unit(sf);
        normalize_bernstein(b);
        isolate_open_unit(sf, b, BigInt(0), 0, roots);
    }

    if (has_one) {
        roots.push_back(ExactRoot::one());
    }
    return roots;
}

// ---------------------------------------------------------------------------
// Exact sign of arbitrary polynomial Q at an ExactRoot r in [0, 1]
// ---------------------------------------------------------------------------
inline int eval_poly_sign_at(const ExactPoly& Q, const ExactRoot& r) {
    if (Q.is_zero()) return 0;
    if (Q.degree() == 0) return Q.c[0].sgn();
    if (r.exact) return Q.eval_sign(r.lo());

    // Exact Bernstein fast-path: if Q never changes sign on [0, 1] and is non-zero at endpoints,
    // its sign is strictly constant everywhere on [0, 1].
    if (Q.degree() >= 1 && Q.degree() <= 4) {
        auto qb = to_bernstein_unit(Q);
        int s0 = qb.front().sgn();
        int sd = qb.back().sgn();
        if (s0 != 0 && sd != 0 && sign_variations(qb) == 0) {
            return s0;
        }
    }

    // First check if Q and r.poly share this exact root
    ExactPoly g = ExactPoly::gcd(Q, r.poly).square_free();
    if (g.degree() >= 1) {
        int sL = g.eval_sign(r.lo());
        int sR = g.eval_sign(r.hi());
        if (sL == 0 || sR == 0 || (sL * sR < 0)) {
            return 0;
        }
    }

    // Isolate Q's roots in [0, 1]; refine r until no root of Q overlaps [r.lo, r.hi]
    auto q_roots = isolate_roots_unit(Q);
    int guard = 0;
    while (!r.exact && ++guard < 256) {
        bool overlap = false;
        for (const auto& qr : q_roots) {
            if (qr.exact) {
                if (qr.lo() >= r.lo() && qr.lo() <= r.hi()) {
                    if (ExactRoot::compare(r, qr) == 0) return 0;
                    overlap = true;
                    break;
                }
            } else {
                if (!(qr.hi() <= r.lo() || r.hi() <= qr.lo())) {
                    if (ExactRoot::compare(r, qr) == 0) return 0;
                    overlap = true;
                    break;
                }
            }
        }
        if (!overlap) break;
        r.refine_once();
    }
    return Q.eval_sign(r.lo());
}

// ---------------------------------------------------------------------------
// Find the sign of P(t_cur + eps) for an arbitrary polynomial P and time t_cur in [0, 1)
// Given the pre-isolated roots of P in [0, 1] in ascending order.
// ---------------------------------------------------------------------------
inline int eval_sign_right_of(
    const ExactPoly& P,
    const ExactRoot& t_cur,
    const std::vector<ExactRoot>& p_roots
) {
    if (P.is_zero()) return 0;
    if (P.degree() == 0) return P.c[0].sgn();

    // Find the first root of P strictly greater than t_cur (or 1 if none)
    ExactRoot next_bound = ExactRoot::one();
    for (const auto& pr : p_roots) {
        if (ExactRoot::compare(pr, t_cur) > 0) {
            next_bound = pr;
            break;
        }
    }

    // Ensure t_cur < next_bound with disjoint intervals so we can pick a dyadic point strictly between them
    int guard = 0;
    while (++guard < 256) {
        if (t_cur.hi() < next_bound.lo()) {
            Dyadic sample = Dyadic::midpoint(t_cur.hi(), next_bound.lo());
            return P.eval_sign(sample);
        }
        if (!t_cur.exact && t_cur.hi() == next_bound.lo()) {
            if (!next_bound.exact) {
                return P.eval_sign(t_cur.hi());
            }
        }
        if (!t_cur.exact && (next_bound.exact || t_cur.exp <= next_bound.exp)) {
            t_cur.refine_once();
        } else if (!next_bound.exact) {
            next_bound.refine_once();
        } else {
            Dyadic sample = Dyadic::midpoint(t_cur.lo(), next_bound.lo());
            return P.eval_sign(sample);
        }
    }
    return P.eval_sign(t_cur.hi());
}

// ---------------------------------------------------------------------------
// Find the earliest time t* in [t_cur, 1) where P(t) enters P > 0
// (i.e., either P(t_cur + eps) > 0 => returns t_cur immediately,
//  or the smallest root r in (t_cur, 1) where P(r + eps) > 0).
// Returns true and sets out_root if found; false otherwise.
// ---------------------------------------------------------------------------
inline bool find_first_positive_crossing(
    const ExactPoly& P,
    const ExactRoot& t_cur,
    ExactRoot& out_root
) {
    if (P.is_zero()) return false;
    if (ExactRoot::compare(t_cur, ExactRoot::one()) >= 0) return false;

    if (P.degree() == 0) {
        if (P.c[0].sgn() > 0) {
            out_root = t_cur;
            return true;
        }
        return false;
    }

    auto roots = isolate_roots_unit(P);

    // 1. Check if P(t_cur + eps) > 0 already
    if (eval_sign_right_of(P, t_cur, roots) > 0) {
        out_root = t_cur;
        return true;
    }

    // 2. Find earliest root strictly in (t_cur, 1) where P transitions to > 0
    for (size_t i = 0; i < roots.size(); ++i) {
        if (ExactRoot::compare(roots[i], t_cur) <= 0) continue;
        if (ExactRoot::compare(roots[i], ExactRoot::one()) >= 0) break;
        if (eval_sign_right_of(P, roots[i], roots) > 0) {
            out_root = roots[i];
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Find the earliest root of a collinearity quadratic f(t) = A*t^2 + B*t + C
// in [t_cur, 1] (used for Edge-Semantic collinear events in Hybrid / Kinetic mode).
// Matches Tri::create_cross semantics: smallest root in [t_cur, 1].
// ---------------------------------------------------------------------------
inline bool find_first_root_ge(
    const ExactPoly& P,
    const ExactRoot& t_cur,
    ExactRoot& out_root
) {
    if (P.degree() <= 0) return false;
    auto roots = isolate_roots_unit(P);
    for (const auto& r : roots) {
        if (ExactRoot::compare(r, t_cur) >= 0) {
            out_root = r;
            return true;
        }
    }
    return false;
}

} // namespace kinetic
