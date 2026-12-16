// Run on Linux with a USA CHD, a PAL CHD and an unrelated or malformed CHD.
#include <filesystem>
#include <string>
#include <iostream>
namespace army::mobile { std::string disc_region(const std::filesystem::path&); }
int main(int argc, char** argv) {
    if (argc != 4) return 2;
    auto usa = army::mobile::disc_region(argv[1]);
    auto pal = army::mobile::disc_region(argv[2]);
    auto other = army::mobile::disc_region(argv[3]);
    std::cout << usa << ", " << pal << ", " << other << '\n';
    return usa != "USA" || pal != "PAL" || other == "PAL" || other == "USA";
}
