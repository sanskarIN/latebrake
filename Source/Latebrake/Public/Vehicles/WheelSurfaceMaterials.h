#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::wheelmaterials
{
// Linear RGB, physically based metalness/roughness, cosmetic only.
// Values describe original fictional wheels, not measured manufacturer data.
enum class Surface : std::uint8_t { Rubber, Alloy, Rotor, Caliper, Swept, Count };
struct Material final
{
    double R, G, B, Metallic, Roughness, Specular;
};
inline constexpr std::array<Material, static_cast<std::size_t>(Surface::Count)> Palette{{
    {0.025, 0.029, 0.034, 0.00, 0.86, 0.35}, // matte rubber
    {0.43,  0.48,  0.53,  1.00, 0.30, 0.50}, // machined alloy
    {0.19,  0.21,  0.23,  1.00, 0.46, 0.50}, // brake rotor
    {0.52,  0.055, 0.035, 0.00, 0.37, 0.50}, // painted caliper
    {0.20,  0.23,  0.26,  1.00, 0.48, 0.50}, // swept metal proxy
}};
inline constexpr bool Valid(Material p) noexcept
{
    const auto unit=[](double n){ return n>=0.0 && n<=1.0; };
    return unit(p.R) && unit(p.G) && unit(p.B) && unit(p.Metallic) &&
        p.Roughness>=0.04 && p.Roughness<=1.0 && unit(p.Specular);
}
inline constexpr const Material* Find(Surface surface) noexcept
{
    const auto i=static_cast<std::size_t>(surface);
    return i<Palette.size() && Valid(Palette[i]) ? &Palette[i] : nullptr;
}
// The mesh slots are fixed by the earlier geometry modules. Keep the
// mapping explicit: calipers are separate components, not wheel slot 3.
inline constexpr const Material* ForWheelSection(std::size_t section) noexcept
{
    switch(section)
    {
        case 0: return Find(Surface::Rubber);
        case 1: return Find(Surface::Alloy);
        case 2: return Find(Surface::Rotor);
        case 3: return Find(Surface::Alloy);
        case 4: return Find(Surface::Swept);
        default: return nullptr;
    }
}
static_assert(Valid(Palette[0]) && Valid(Palette[1]) && Valid(Palette[2]) &&
    Valid(Palette[3]) && Valid(Palette[4]));
static_assert(ForWheelSection(0)->Metallic==0.0);
static_assert(ForWheelSection(3)==ForWheelSection(1));
} // namespace latebrake::wheelmaterials
