#pragma once
// A worksheet function such as f(x) = sin(x)·e^(−x/5), compiled to a few
// numeric steps on doubles. The graph evaluates it thousands of times while
// you drag, so this runs without libqalculate (which is slow per point and
// lives on its own thread). worker.cpp builds these from libqalculate's
// parse tree; anything it can't express here is left off the graph.
#include <QHash>
#include <QMetaType>
#include <QString>
#include <memory>
#include <vector>

struct Program
{
    enum Op : unsigned char { Const, X, Load, Store, Add, Sub, Mul, Div, Pow, Neg, Fn1, Fn2 };
    enum Fn : unsigned char {
        Sin, Cos, Tan, Asin, Acos, Atan, Sinh, Cosh, Tanh, Asinh, Acosh, Atanh, Sec, Csc, Cot,
        Exp, Ln, Log10, Log2, Sqrt, Cbrt, Abs, Floor, Ceil, Round, Trunc, Sign, Gamma, Erf, Erfc,
        // two arguments
        Atan2, Min, Max, Mod, Rem, Root, LogBase, Hypot
    };
    struct Step
    {
        Op op;
        unsigned char fn = 0;
        unsigned short slot = 0;
        double value = 0;
    };
    std::vector<Step> steps;
    int stackNeeded = 0;
    int registers = 0;

    static constexpr int MaxStack = 64;
    static constexpr int MaxRegisters = 16;

    /** The value at x; NaN where the function isn't defined (or isn't real). */
    double operator()(double x) const;
};

using ProgramPtr = std::shared_ptr<const Program>;
using ProgramMap = QHash<QString, ProgramPtr>;
Q_DECLARE_METATYPE(ProgramMap)
