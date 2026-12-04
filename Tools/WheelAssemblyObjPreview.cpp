#include "Vehicles/WheelAssemblyObjPreview.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>

int main(int argc, char** argv)
{
    if (argc != 2 && argc != 3)
    {
        std::cerr << "Usage: latebrake-wheel-obj-preview OUTPUT_DIRECTORY "
                     "[compact|standard|detail]\n"
                  << "Exports Sharp/Swept OBJ meshes and a shared MTL. "
                     "NOT a playable Unreal game.\n";
        return 2;
    }
    using latebrake::wheelmesh::Quality;
    Quality quality = Quality::Standard;
    if (argc == 3)
    {
        const std::string_view selected(argv[2]);
        if (selected == "compact") quality = Quality::Compact;
        else if (selected == "standard") quality = Quality::Standard;
        else if (selected == "detail") quality = Quality::Detail;
        else
        {
            std::cerr << "Invalid quality. Use compact, standard or detail.\n";
            return 2;
        }
    }
    const std::filesystem::path directory(argv[1]);
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error)
    {
        std::cerr << "Cannot create output directory: " << error.message() << '\n';
        return 3;
    }
    const auto write = [&](std::string_view name, auto callback)
    {
        std::ofstream file(directory / std::string(name),
            std::ios::binary | std::ios::trunc);
        return file && callback(file) && static_cast<bool>(file.flush());
    };
    constexpr std::string_view materialName = "LateBrakeWheelAssembly.mtl";
    if (!write(materialName,
            [](std::ostream& file) {
                return latebrake::wheelpreview::WriteWheelAssemblyMtl(file);
            }) ||
        !write("LateBrakeWheelAssembly_Sharp.obj",
            [&](std::ostream& file) {
                return latebrake::wheelpreview::WriteWheelAssemblyObj(
                    file, quality, latebrake::wheelpreview::Mode::Sharp,
                    materialName);
            }) ||
        !write("LateBrakeWheelAssembly_Swept.obj",
            [&](std::ostream& file) {
                return latebrake::wheelpreview::WriteWheelAssemblyObj(
                    file, quality, latebrake::wheelpreview::Mode::Swept,
                    materialName);
            }))
    {
        std::cerr << "Failed writing wheel preview. Discard incomplete output.\n";
        return 4;
    }
    std::cout << "Exported 2 visual wheel assemblies + material swatches ("
              << (quality == Quality::Detail ? "detail" :
                  quality == Quality::Compact ? "compact" : "standard")
              << "). Native Unreal rendering still requires engine QA.\n";
    return 0;
}
