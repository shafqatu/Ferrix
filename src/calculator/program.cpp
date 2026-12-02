#include "program.h"

#include <cmath>

static double fn1(unsigned char fn, double a)
{
    switch (fn) {
    case Program::Sin: return std::sin(a);
    case Program::Cos: return std::cos(a);
    case Program::Tan: return std::tan(a);
    case Program::Asin: return std::asin(a);
    case Program::Acos: return std::acos(a);
    case Program::Atan: return std::atan(a);
    case Program::Sinh: return std::sinh(a);
    case Program::Cosh: return std::cosh(a);
    case Program::Tanh: return std::tanh(a);
    case Program::Asinh: return std::asinh(a);
    case Program::Acosh: return std::acosh(a);
    case Program::Atanh: return std::atanh(a);
    case Program::Sec: return 1.0 / std::cos(a);
    case Program::Csc: return 1.0 / std::sin(a);
    case Program::Cot: return 1.0 / std::tan(a);
    case Program::Exp: return std::exp(a);
    case Program::Ln: return a > 0 ? std::log(a) : (a == 0 ? -INFINITY : NAN);
    case Program::Log10: return a > 0 ? std::log10(a) : (a == 0 ? -INFINITY : NAN);
    case Program::Log2: return a > 0 ? std::log2(a) : (a == 0 ? -INFINITY : NAN);
    case Program::Sqrt: return a >= 0 ? std::sqrt(a) : NAN;
    case Program::Cbrt: return std::cbrt(a);
    case Program::Abs: return std::fabs(a);
    case Program::Floor: return std::floor(a);
    case Program::Ceil: return std::ceil(a);
    case Program::Round: return std::round(a);
    case Program::Trunc: return std::trunc(a);
    case Program::Sign: return a > 0 ? 1.0 : (a < 0 ? -1.0 : 0.0);
    case Program::Gamma: return std::tgamma(a);
    case Program::Erf: return std::erf(a);
    case Program::Erfc: return std::erfc(a);
    }
    return NAN;
}

static double fn2(unsigned char fn, double a, double b)
{
    switch (fn) {
    case Program::Atan2: return std::atan2(a, b);
    case Program::Min: return std::fmin(a, b);
    case Program::Max: return std::fmax(a, b);
    case Program::Mod: { const double r = std::fmod(a, b); return (r != 0 && ((r < 0) != (b < 0))) ? r + b : r; }
    case Program::Rem: return std::fmod(a, b);
    case Program::Root: {
        // An odd root of a negative number is real: root(−8, 3) = −2
        if (a < 0 && std::fmod(b, 2.0) != 0 && b == std::trunc(b)) return -std::pow(-a, 1.0 / b);
        return std::pow(a, 1.0 / b);
    }
    case Program::LogBase: return std::log(a) / std::log(b);
    case Program::Hypot: return std::hypot(a, b);
    }
    return NAN;
}

double Program::operator()(double x) const
{
    double stack[MaxStack];
    double reg[MaxRegisters];
    int sp = 0;
    for (const Step &s : steps) {
        switch (s.op) {
        case Const: stack[sp++] = s.value; break;
        case X: stack[sp++] = x; break;
        case Load: stack[sp++] = reg[s.slot]; break;
        case Store: reg[s.slot] = stack[--sp]; break;
        case Add: --sp; stack[sp - 1] += stack[sp]; break;
        case Sub: --sp; stack[sp - 1] -= stack[sp]; break;
        case Mul: --sp; stack[sp - 1] *= stack[sp]; break;
        case Div: --sp; stack[sp - 1] /= stack[sp]; break;
        case Pow: {
            --sp;
            const double base = stack[sp - 1], e = stack[sp];
            // (−8)^(1/3): std::pow says NaN; with an exponent that is 1/odd, take the real root
            if (base < 0 && e != std::trunc(e)) {
                const double inv = 1.0 / e;
                if (std::fabs(inv - std::round(inv)) < 1e-12 && std::fmod(std::round(inv), 2.0) != 0) {
                    stack[sp - 1] = -std::pow(-base, e);
                    break;
                }
            }
            stack[sp - 1] = std::pow(base, e);
            break;
        }
        case Neg: stack[sp - 1] = -stack[sp - 1]; break;
        case Fn1: stack[sp - 1] = fn1(s.fn, stack[sp - 1]); break;
        case Fn2: --sp; stack[sp - 1] = fn2(s.fn, stack[sp - 1], stack[sp]); break;
        }
    }
    return sp == 1 ? stack[0] : NAN;
}
