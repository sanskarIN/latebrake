#pragma once

#include "Vehicles/FixedBrakeCaliperMesh.h"
#include "Vehicles/SweptWheelAlloy.h"
#include "Vehicles/TreadedWheelMesh.h"
#include "Vehicles/WheelSurfaceMaterials.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <string_view>

namespace latebrake::wheelpreview
{
// A static, engine-independent visual audit of the exact wheel sections
// uploaded in the Unreal pawn. No animated runtime, physics, GPU PBR shading
// or playable game is implied by an OBJ preview.
enum class Mode { Sharp, Swept };
inline constexpr std::array<const char*, 5> Names{{
    "Rubber", "Alloy", "Rotor", "Swept", "Caliper"
}};
// Runtime enum order is Caliper then Swept; preview group order is the
// inverse. Keep this mapping explicit so MTL swatches cannot be exchanged.
inline constexpr std::array<wheelmaterials::Surface, 5> PaletteSlots{{
    wheelmaterials::Surface::Rubber, wheelmaterials::Surface::Alloy,
    wheelmaterials::Surface::Rotor, wheelmaterials::Surface::Swept,
    wheelmaterials::Surface::Caliper
}};

inline bool ValidMtlBasename(std::string_view name) noexcept
{
    if (name.empty() || name.size() > 80 || name == "." || name == ".." ||
        name.find("..") != std::string_view::npos)
        return false;
    for (const unsigned char ch : name)
    {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-'))
            return false;
    }
    return true;
}

struct Part final
{
    const wheelmesh::Section* Geometry;
    const char* Group;
    const char* Material;
};

inline bool ValidPart(const wheelmesh::Section& section) noexcept
{
    if (section.Vertices.empty() || section.Indices.empty() ||
        section.Indices.size() % 3 != 0 || section.Vertices.size() > 8000 ||
        section.Indices.size() / 3 > 12000)
        return false;
    for (const auto& vertex : section.Vertices)
    {
        if (!wheelmesh::Finite(vertex.Position) || !wheelmesh::Finite(vertex.Normal) ||
            !std::isfinite(vertex.U) || !std::isfinite(vertex.V) ||
            std::abs(wheelmesh::Length(vertex.Normal) - 1.0) > 1e-7 ||
            vertex.U < 0.0 || vertex.U > 1.0 ||
            vertex.V < 0.0 || vertex.V > 1.0)
            return false;
    }
    for (std::size_t i = 0; i < section.Indices.size(); i += 3)
    {
        const auto a = section.Indices[i];
        const auto b = section.Indices[i + 1];
        const auto c = section.Indices[i + 2];
        if (a >= section.Vertices.size() || b >= section.Vertices.size() ||
            c >= section.Vertices.size() || a == b || b == c || a == c)
            return false;
    }
    return true;
}

inline void AppendPart(std::ostream& out, const Part& part,
    std::size_t& baseVertex)
{
    const auto& section = *part.Geometry;
    out << "g " << part.Group << '\n'
        << "usemtl " << part.Material << '\n';
    // Source spindle centimetres -> OBJ metres, Y-up, positive determinant:
    // (X,Y,Z) -> (X,Z,-Y). Normals use that same rigid transform.
    for (const auto& v : section.Vertices)
        out << "v " << v.Position.X / 100.0 << ' '
            << v.Position.Z / 100.0 << ' ' << -v.Position.Y / 100.0 << '\n';
    for (const auto& v : section.Vertices)
        out << "vt " << v.U << ' ' << 1.0 - v.V << '\n';
    for (const auto& v : section.Vertices)
        out << "vn " << v.Normal.X << ' ' << v.Normal.Z << ' '
            << -v.Normal.Y << '\n';
    for (std::size_t i = 0; i < section.Indices.size(); i += 3)
    {
        out << 'f';
        for (int corner = 0; corner < 3; ++corner)
        {
            const auto index = baseVertex + section.Indices[
                i + static_cast<std::size_t>(corner)] + 1;
            out << ' ' << index << '/' << index << '/' << index;
        }
        out << '\n';
    }
    baseVertex += section.Vertices.size();
}

// Emit atomically after validating every section. Rejections never leave
// partial OBJ records in the caller's stream. Both appearances derive from
// the same detailed tyre; only the alloy's fast visual proxy changes.
inline bool WriteWheelAssemblyObj(std::ostream& out,
    wheelmesh::Quality quality, Mode mode,
    std::string_view mtlBasename)
{
    if (!ValidMtlBasename(mtlBasename) ||
        (mode != Mode::Sharp && mode != Mode::Swept))
        return false;
    const auto wheel = wheelmesh::BuildProductionWheel(quality);
    const auto caliper = wheelmesh::BuildFixedBrakeCaliper(quality);
    if (!wheel.Valid || !caliper.Valid) return false;
    wheelmesh::SweptWheelAlloy swept;
    if (mode == Mode::Swept)
    {
        swept = wheelmesh::BuildSweptWheelAlloy(quality);
        if (!swept.Valid) return false;
    }
    const std::array<Part, 5> parts{{
        {&wheel.Sections[0], "DetailedTire", Names[0]},
        {mode == Mode::Sharp ? &wheel.Sections[1] : &swept.Metal,
            "Alloy", Names[1]},
        {&wheel.Sections[2], "BrakeRotor", Names[2]},
        {mode == Mode::Sharp ? nullptr : &swept.Bands,
            "SweptCoverage", Names[3]},
        {&caliper.Geometry, "StationaryBrakeCaliper", Names[4]}
    }};
    for (const auto& part : parts)
        if (part.Geometry && !ValidPart(*part.Geometry))
            return false;

    std::ostringstream draft;
    draft << std::fixed << std::setprecision(6);
    draft << "# LateBrake source wheel preview, NOT a cooked Unreal game\n"
          << "# Y-up metres; source (X,Y,Z) centimetres -> (X,Z,-Y)\n"
          << "# Caliper is stationary relative to wheel steering, NEVER rolls\n"
          << "# SweptCoverage is geometric approximation, NOT optical motion blur\n"
          << "mtllib " << mtlBasename << '\n'
          << "o LateBrakeWheelAssembly_"
          << (mode == Mode::Sharp ? "Sharp" : "Swept") << '\n';
    std::size_t baseVertex = 0;
    for (const auto& part : parts)
        if (part.Geometry) AppendPart(draft, part, baseVertex);
    if (!draft) return false;
    out << draft.str();
    return static_cast<bool>(out);
}

// The .mtl swatches approximate the game's linear-PBR palette for visual
// geometry review only. Wavefront MTL cannot reproduce native UE shaders.
inline bool WriteWheelAssemblyMtl(std::ostream& out)
{
    for (std::size_t i = 0; i < Names.size(); ++i)
    {
        if (!wheelmaterials::Find(PaletteSlots[i]))
            return false;
    }
    std::ostringstream draft;
    draft << std::fixed << std::setprecision(6)
          << "# Static source-colour preview, NOT Unreal PBR material proof\n";
    for (std::size_t i = 0; i < Names.size(); ++i)
    {
        const auto& surface = *wheelmaterials::Find(
            static_cast<wheelmaterials::Surface>(i));
        draft << "newmtl " << Names[i] << '\n'
              << "Ka 0.000000 0.000000 0.000000\n"
              << "Kd " << surface.R << ' ' << surface.G << ' '
              << surface.B << '\n'
              << "Ks " << surface.Specular << ' ' << surface.Specular
              << ' ' << surface.Specular << '\n'
              << "Ns " << 1.0 + (1.0 - surface.Roughness) * 200.0
              << "\nd 1.000000\n\n";
    }
    if (!draft) return false;
    out << draft.str();
    return static_cast<bool>(out);
}
static_assert(Names.size() == PaletteSlots.size());
static_assert(PaletteSlots[3] == wheelmaterials::Surface::Swept);
static_assert(PaletteSlots[4] == wheelmaterials::Surface::Caliper);
} // namespace latebrake::wheelpreview
