#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace latebrake::controls
{
struct CurveEvaluation final
{
    double Input = 0.0;
    double Output = 0.0;
    double Derivative = 0.0;
    bool Monotonic = true;
    bool Clamped = false;
    bool Valid = false;
};

inline double SignedPow(double value, double exponent) noexcept
{
    if (!Finite(value) || !Finite(exponent) || exponent <= 0.0) return 0.0;
    const double magnitude = std::pow(std::abs(value), exponent);
    return std::copysign(magnitude, value);
}

inline double EvaluateCurveRaw(double input, CurveParameters parameters) noexcept
{
    if (!parameters.Valid() || !Finite(input)) return 0.0;
    const double x = ClampSigned(input);
    switch (parameters.Kind)
    {
    case CurveKind::Linear:
        return x;
    case CurveKind::Expo:
    {
        const double exponent = std::max(0.05, 1.0 + parameters.Expo);
        return SignedPow(x, exponent);
    }
    case CurveKind::SmoothStep:
    {
        const double magnitude = std::abs(x);
        const double y = magnitude * magnitude * (3.0 - 2.0 * magnitude);
        return std::copysign(y, x);
    }
    case CurveKind::Progressive:
    {
        const double magnitude = std::abs(x);
        const double expo = std::clamp(parameters.Expo, 0.0, 4.0);
        const double mix = std::clamp(expo / 4.0, 0.0, 1.0);
        const double quadratic = magnitude * magnitude;
        return std::copysign(std::lerp(magnitude, quadratic, mix), x);
    }
    case CurveKind::CustomCubic:
    {
        const double y = ((parameters.CubicA * x + parameters.CubicB) * x +
                          parameters.CubicC) * x + parameters.CubicD;
        return std::clamp(y, -1.0, 1.0);
    }
    }
    return x;
}

inline CurveEvaluation EvaluateCurve(double input, CurveParameters parameters) noexcept
{
    CurveEvaluation result;
    result.Input = input;
    if (!parameters.Valid() || !Finite(input)) return result;
    const double clamped = ClampSigned(input);
    result.Clamped = clamped != input;
    const double output = EvaluateCurveRaw(clamped, parameters) * parameters.Gain;
    result.Output = std::clamp(output, -1.0, 1.0);

    constexpr double h = 1.0e-4;
    const double left = EvaluateCurveRaw(std::max(-1.0, clamped - h), parameters);
    const double right = EvaluateCurveRaw(std::min(1.0, clamped + h), parameters);
    const double span = std::min(1.0, clamped + h) - std::max(-1.0, clamped - h);
    result.Derivative = span > ControlEpsilon ? (right - left) / span : 0.0;
    result.Monotonic = result.Derivative >= -1.0e-4;
    result.Valid = Finite(result.Output) && Finite(result.Derivative);
    return result;
}

struct CurveAudit final
{
    double MinimumOutput = 0.0;
    double MaximumOutput = 0.0;
    double MaximumSlope = 0.0;
    double MinimumSlope = 0.0;
    double MaximumSymmetryError = 0.0;
    bool Centered = false;
    bool Monotonic = false;
    bool Bounded = false;
    bool Valid = false;
};

inline CurveAudit AuditCurve(CurveParameters parameters, std::size_t samples = 257) noexcept
{
    CurveAudit audit;
    if (!parameters.Valid() || samples < 3 || samples > 4097) return audit;
    audit.MinimumOutput = std::numeric_limits<double>::infinity();
    audit.MaximumOutput = -std::numeric_limits<double>::infinity();
    audit.MinimumSlope = std::numeric_limits<double>::infinity();
    audit.MaximumSlope = -std::numeric_limits<double>::infinity();
    double previous = 0.0;
    bool hasPrevious = false;
    bool monotonic = true;
    bool bounded = true;
    for (std::size_t i = 0; i < samples; ++i)
    {
        const double x = -1.0 + 2.0 * static_cast<double>(i) /
                                  static_cast<double>(samples - 1);
        const auto eval = EvaluateCurve(x, parameters);
        if (!eval.Valid) return {};
        audit.MinimumOutput = std::min(audit.MinimumOutput, eval.Output);
        audit.MaximumOutput = std::max(audit.MaximumOutput, eval.Output);
        audit.MinimumSlope = std::min(audit.MinimumSlope, eval.Derivative);
        audit.MaximumSlope = std::max(audit.MaximumSlope, eval.Derivative);
        bounded = bounded && eval.Output >= -1.0 - 1.0e-9 && eval.Output <= 1.0 + 1.0e-9;
        if (hasPrevious && eval.Output + 1.0e-7 < previous) monotonic = false;
        previous = eval.Output;
        hasPrevious = true;

        const double mirror = EvaluateCurve(-x, parameters).Output;
        audit.MaximumSymmetryError = std::max(
            audit.MaximumSymmetryError, std::abs(eval.Output + mirror));
    }
    audit.Centered = std::abs(EvaluateCurve(0.0, parameters).Output) <= 1.0e-8;
    audit.Monotonic = monotonic;
    audit.Bounded = bounded;
    audit.Valid = Finite(audit.MinimumOutput) && Finite(audit.MaximumOutput) &&
                  Finite(audit.MinimumSlope) && Finite(audit.MaximumSlope) &&
                  Finite(audit.MaximumSymmetryError);
    return audit;
}

inline CurveParameters SafeLinearCurve() noexcept
{
    return {};
}

inline CurveParameters SteeringCurve(double expo, double gain = 1.0) noexcept
{
    CurveParameters result;
    result.Kind = CurveKind::Expo;
    result.Expo = std::clamp(expo, -0.8, 3.0);
    result.Gain = std::clamp(gain, 0.25, 2.0);
    return result;
}

inline CurveParameters TriggerCurve(double progressiveAmount) noexcept
{
    CurveParameters result;
    result.Kind = CurveKind::Progressive;
    result.Expo = std::clamp(progressiveAmount, 0.0, 4.0);
    return result;
}

} // namespace latebrake::controls
