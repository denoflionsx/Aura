#include "host/config_file.h"

#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>

int main()
{
    namespace fs = std::filesystem;
    namespace config = host::config;
    auto directory = fs::temp_directory_path() / ("aura-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(directory));
    const auto file = directory / "options.ini";
#ifdef _WIN32
    assert(_putenv_s("IMOQ_CONFIG_PATH", file.u8string().c_str()) == 0);
#else
    assert(setenv("IMOQ_CONFIG_PATH", file.c_str(), 1) == 0);
#endif

    const std::string path(1024, 'x');
    std::ofstream(file) << "coop\nscale = 1 # old\nbase = " << path << "\nscale = 2 ; active\n";
    auto options = config::Startup_Options();
    assert(options.size() == 3 && options.back().Line == 4);
    assert(config::get("coop") == "true");
    assert(config::get("base") == path);
    assert(config::get("scale") == "2");
    assert(config::set("scale", "3"));
    assert(config::get("scale") == "3" && config::at_start("scale") == "2");
    assert(config::set("scale", ""));
    assert(config::get("scale").empty());

    auto temporary = directory / "options.ini.tmp";
    assert(fs::create_directory(temporary));
    assert(!config::set("coop", "false"));
    assert(config::get("coop") == "true");
    std::ifstream input(file);
    std::string text((std::istreambuf_iterator<char>(input)), {});
    assert(text == "coop\n# old\nbase = " + path + "\n; active\n");
    input.close();
    assert(fs::remove(temporary));
    assert(fs::remove(file));
    assert(fs::remove(directory));
}
