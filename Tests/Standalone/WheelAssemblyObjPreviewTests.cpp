#include "Vehicles/WheelAssemblyObjPreview.h"

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>

namespace
{
void Check(bool ok, const char* message)
{
    if (!ok)
    {
        std::cerr << "WheelAssemblyObjPreview FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
std::size_t CountLines(std::string_view data, std::string_view prefix)
{
    std::size_t count = 0;
    std::size_t start = 0;
    while (start < data.size())
    {
        if (data.substr(start, prefix.size()) == prefix) ++count;
        const auto line = data.find('\n', start);
        if (line == std::string_view::npos) break;
        start = line + 1;
    }
    return count;
}
}

int main()
{
    using namespace latebrake;
    using namespace latebrake::wheelpreview;
    std::ostringstream mtl;
    Check(WriteWheelAssemblyMtl(mtl), "all five material swatches exported");
    for (const char* name : Names)
        Check(mtl.str().find(std::string("newmtl ") + name + "\n") !=
            std::string::npos, "all material sections present");
    Check(CountLines(mtl.str(), "newmtl ") == 5, "exactly five MTL swatches");
    // Swapped caliper/sweep colours are deceptively plausible and can pass
    // basic OBJ structure checks. Pin the runtime palette mapping exactly.
    Check(mtl.str().find("newmtl Swept\nKd") == std::string::npos,
        "MTL has standard material lines, not truncated records");
    const auto sweptAt = mtl.str().find("newmtl Swept\n");
    const auto caliperAt = mtl.str().find("newmtl Caliper\n");
    Check(sweptAt != std::string::npos && caliperAt != std::string::npos,
        "swept and caliper sections exported");
    Check(mtl.str().find("Kd 0.200000 0.230000 0.260000", sweptAt) !=
        std::string::npos, "swept coverage uses its own metal swatch");
    Check(mtl.str().find("Kd 0.520000 0.055000 0.035000", caliperAt) !=
        std::string::npos, "fixed caliper uses the painted caliper swatch");

    for (const auto quality : {wheelmesh::Quality::Compact,
         wheelmesh::Quality::Standard, wheelmesh::Quality::Detail})
    {
        const auto sharp = wheelmesh::BuildProductionWheel(quality);
        const auto caliper = wheelmesh::BuildFixedBrakeCaliper(quality);
        const auto swept = wheelmesh::BuildSweptWheelAlloy(quality);
        Check(sharp.Valid && caliper.Valid && swept.Valid,
            "production geometry variants must all validate");

        for (const auto mode : {Mode::Sharp, Mode::Swept})
        {
            std::ostringstream stream;
            Check(WriteWheelAssemblyObj(stream, quality, mode,
                "LateBrakeWheelAssembly.mtl"), "valid wheel exported");
            const auto source = stream.str();
            const std::size_t vertices = sharp.Sections[0].Vertices.size() +
                (mode == Mode::Sharp ? sharp.Sections[1].Vertices.size()
                                     : swept.Metal.Vertices.size()) +
                sharp.Sections[2].Vertices.size() +
                (mode == Mode::Sharp ? 0 : swept.Bands.Vertices.size()) +
                caliper.Geometry.Vertices.size();
            const std::size_t triangles = sharp.Sections[0].Indices.size() / 3 +
                (mode == Mode::Sharp ? sharp.Sections[1].Indices.size()
                                     : swept.Metal.Indices.size()) / 3 +
                sharp.Sections[2].Indices.size() / 3 +
                (mode == Mode::Sharp ? 0 : swept.Bands.Indices.size() / 3) +
                caliper.Geometry.Indices.size() / 3;
            Check(CountLines(source, "v ") == vertices,
                "position count preserves original mesh sections");
            Check(CountLines(source, "vt ") == vertices,
                "UV count mirrors position count");
            Check(CountLines(source, "vn ") == vertices,
                "normal count mirrors position count");
            Check(CountLines(source, "f ") == triangles,
                "triangle count preserves source geometry");
            Check(CountLines(source, "g ") ==
                (mode == Mode::Sharp ? 4u : 5u),
                "groups reflect sharp/swept caliper presentation");
            Check(source.find("g StationaryBrakeCaliper\n") !=
                std::string::npos, "caliper is a distinct group");
            Check((source.find("g SweptCoverage\n") != std::string::npos) ==
                (mode == Mode::Swept),
                "fast mode substitutes a real coverage band");
            Check(source.find("mtllib LateBrakeWheelAssembly.mtl\n") !=
                std::string::npos, "material reference maintained");
            // One-based OBJ f indices must stay inside the global counts.
            std::istringstream lines(source);
            std::string line;
            std::size_t faces = 0;
            while (std::getline(lines, line))
            {
                if (line.rfind("f ", 0) != 0) continue;
                std::istringstream face(line.substr(2));
                for (int c = 0; c < 3; ++c)
                {
                    std::string tuple;
                    Check(static_cast<bool>(face >> tuple),
                        "every face has three corners");
                    const auto slash = tuple.find('/');
                    Check(slash != std::string::npos, "face includes UV/normal");
                    const std::size_t index = std::stoull(tuple.substr(0, slash));
                    Check(index >= 1 && index <= vertices,
                        "all faces index existing vertices");
                    Check(tuple == std::to_string(index) + "/" +
                        std::to_string(index) + "/" + std::to_string(index),
                        "position, UV, normal share the same global index");
                }
                std::string extra;
                Check(!(face >> extra), "only triangular faces exported");
                ++faces;
            }
            Check(faces == triangles, "every valid triangle written exactly once");
            std::ostringstream again;
            Check(WriteWheelAssemblyObj(again, quality, mode,
                "LateBrakeWheelAssembly.mtl") && again.str() == source,
                "same input produces exactly identical OBJ bytes");
        }
    }
    for (const auto name : {"", ".", "..", "../w.mtl",
        "x/w.mtl", "bad name.mtl", "unsafe..mtl"})
    {
        std::ostringstream stream;
        Check(!WriteWheelAssemblyObj(stream, wheelmesh::Quality::Standard,
            Mode::Sharp, name) && stream.str().empty(),
            "unsafe/empty material basenames fail before all writes");
    }
    for (auto mode : {Mode::Sharp, Mode::Swept})
    {
        std::ostringstream output;
        Check(!WriteWheelAssemblyObj(output,
            static_cast<wheelmesh::Quality>(99), mode,
            "Wheel.mtl") && output.str().empty(),
            "unsupported wheel quality fails without partial files");
    }
    std::ostringstream invalidMode;
    Check(!WriteWheelAssemblyObj(invalidMode,
        wheelmesh::Quality::Standard, static_cast<Mode>(99), "Wheel.mtl") &&
        invalidMode.str().empty(),
        "unknown visual appearance must never write a misleading OBJ");
    std::cout << "WheelAssemblyObjPreview passed: 3 qualities, 2 modes, "
                 "exact counts, face indices and deterministic exports\n";
}
