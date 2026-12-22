// See games.h.
#include "games.h"

#ifdef IMOQ_HAVE_ASSETS
#include "assets/iso.h"
#endif

namespace port {

const char* game_name(const std::string& boot_file)
{
#ifdef IMOQ_HAVE_ASSETS
    static const char* const names[] = { nullptr, ".hack//INFECTION", ".hack//MUTATION", ".hack//OUTBREAK", ".hack//QUARANTINE" };
    return names[assets::volume_of_boot_file(boot_file)];
#else
    if (boot_file == "SLUS_202.67") {
        return ".hack//INFECTION";
    }
    return boot_file == "SLUS_205.64" ? ".hack//QUARANTINE" : nullptr;
#endif
}

std::string window_title(const std::string& boot_file)
{
    const char* name = game_name(boot_file);
    return name ? std::string("Aura - ") + name : std::string("Aura");
}

} // namespace port
