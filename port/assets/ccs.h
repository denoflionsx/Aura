// CCS files as editable folders and back (docs/modernization.md, milestone 7): a C++ port of the
// decomp's tools/assets (asset-research branch: ccs.py, chunks.py, setup_chunks.py,
// frame_chunks.py, frames.py, model.py, collision.py, animation.py, png.py, wav.py), producing
// the same folders (ccs.json, textures/, palettes/, models/, animations/, collisions/,
// frames.json, audio.wav, other.bin) and packing an unedited folder back byte for byte.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ps2 {
class ZipReader;
}

namespace assets {

// A relative path taken from an asset file or a mod (a manifest's "data" or "image", a zip
// entry's name, a glTF buffer's uri) as a path, '\\' read as '/'; throws std::runtime_error when it
// could leave its folder (absolute, a drive or root, a "." or ".." part, a ':'). Mods are files
// from anyone: every such path goes through this before it's read or written.
std::filesystem::path safe_relative(const std::string& utf8);

// A decompressed CCS file into `dir` (created).
void ccs_unpack(const std::vector<uint8_t>& data, const std::filesystem::path& dir);

// A folder ccs_unpack (or the Python tool) wrote, edited or not, back to a CCS file.
std::vector<uint8_t> ccs_pack(const std::filesystem::path& dir);

// An unpacked tree's DATA.BIN members as plain files in the asset overlay's layout (archive.cpp):
// OUT/DATA/<category>/<name>. The count written.
int pack_data_bin(const std::filesystem::path& src, const std::filesystem::path& out);

// STREAM's cutscene archives into DIR/STREAM/ (stream.cpp), from the disc. The count unpacked.
int unpack_stream(const std::filesystem::path& out, bool write_payloads = true); // (false: streams.json only)

// SNDDATA.BIN's sound banks into DIR/DATA/SNDDATA/ (sound.cpp), from the disc. The count unpacked.
int unpack_sound(const std::filesystem::path& out, bool write_payloads = true); // (false: SNDDATA.json only)

// The voice banks into DIR/VOICE/ and DIR/VOICE_E/ (voice.cpp), from the disc. The count of banks.
int unpack_voice(const std::filesystem::path& out);

// A mod's edited voice lines ("VOICE/<BANK>.BIN/<line>.wav" -> its file): appended to their banks
// and the voice tables' entries pointed at them. The count of lines placed.
int patch_voice_with(const std::map<std::string, std::filesystem::path>& lines);

// The executable's text and parameter tables into DIR/TEXT/ (text.cpp), from the disc. The count.
int unpack_text(const std::filesystem::path& out);
std::string Decode_CP932(const std::string& raw);

// The disc's pass-through files and its image layout (iso/) into DIR (disc.cpp). The count written.
int unpack_disc_rest(const std::filesystem::path& out);

// The asset overlay's edited TEXT/<unit>.json written into the game's tables (text.cpp). The count.
int patch_text(const std::filesystem::path& dir);

// A table the game registered (game/include/source/*_registry.inc): its memory and size, or null.
void* registered_table(const std::string& unit, const std::string& name, size_t* bytes);
// Every table a unit registered: name, address, size
struct RegisteredTable {
    std::string name;
    void* address;
    size_t bytes;
};
std::vector<RegisteredTable> registered_tables(const std::string& unit);
// Every typed table of this type, in any unit (tools/gen_text_registry.py: "T:VOICE_DATA")
std::vector<RegisteredTable> registered_tables_of_type(const std::string& type);

// The asset overlay's edited STREAM members (stream.cpp): each packed, gzipped and appended to an
// extended copy of its STREAM file, the game's stream tables pointed at it. The count of members.
int patch_streams(const std::filesystem::path& dir);

// SRC's sound banks rebuilt into OUT/DATA/SNDDATA.BIN (sound.cpp). The count of banks.
int pack_sound(const std::filesystem::path& src, const std::filesystem::path& out);

// The asset overlay's edited sound banks (sound.cpp): each packed and appended to an extended copy
// of SNDDATA.BIN, snddtbl's entries pointed at it. The count of banks.
int patch_sound(const std::filesystem::path& dir);

class Json;

// animation.encode: an animations/*.json as its chunk payload (ccs.cpp).
std::vector<uint8_t> animation_bytes(const Json& animation);

// The alpha values a PNG's pixels use (png.read: through its palette when indexed).
std::set<int> png_alpha_values(const std::filesystem::path& path);

// gltf.export: DIR/blender/<file>.gltf, .bin and .basis.json for a CCS folder (gltf.cpp). The count
// of meshes.
int gltf_export(const std::filesystem::path& dir);

// gltf.import_: the models/*.json and animations/*.json whose geometry or motion in DIR/blender/
// differs, rewritten. Their paths, relative to DIR.
std::vector<std::string> gltf_import(const std::filesystem::path& dir);

// The asset overlay's cache of packed members, <assets>/.cache (cache.cpp): opened per launch; an
// entry's key is its identity and its folder's (or file's) names, sizes and times; entries no
// launch used are removed by cache_sweep (at the end of start-up).
void cache_open(const std::filesystem::path& assets_dir);
std::string cache_key(const std::string& identity, const std::filesystem::path& path);
std::optional<std::vector<uint8_t>> cache_get(const std::string& name);
void cache_put(const std::string& name, const std::vector<uint8_t>& bytes);
// An entry's file, when the cache has it (marked used, counted as a hit): read from in place.
std::optional<std::filesystem::path> cache_file(const std::string& name);
int cache_sweep();
// A file or folder in the cache this launch used (mods.cpp: unpacked archives, indexes): kept by the sweep.
void cache_mark_used(const std::string& name);

// An unpacked tree's snapshot (<tree>/.unpacked: every file's size and time as written), made at
// the end of --unpack.
bool tree_snapshot_write(const std::filesystem::path& tree);
// Whether a file of the tree, or any in a folder of it, was edited since it was unpacked: its size
// or time differs from the snapshot, or it's new. Without a snapshot: newer than unpacked_at.
bool tree_edited(const std::filesystem::path& tree, const std::filesystem::path& path, std::filesystem::file_time_type unpacked_at);
// ccs_pack through the cache (Blender's edits imported only when something changed): the cache's
// file when it has the member (to be read in place), else the member packed into *packed (and cached).
std::optional<std::filesystem::path> ccs_pack_cached(const std::filesystem::path& dir, const std::string& identity, std::vector<uint8_t>* packed);

// The base archive (packaging): every file of the disc as the game reads it, DATA.BIN's members
// as DATA/<category>/<name> (gzipped as the disc has them, once their unpacked folders repack to
// the same bytes), packed from the unpacked tree at `tree` (DATA.BIN, with
// PC_AssetsUnpack, and the sound banks unpacked there just before) and checked against the disc,
// the rest as the disc has them. Written to `out` (through a temporary file). The count of files.
// A file the base archive takes from elsewhere than the disc it's built from (another volume's
// disc, or one built at the first launch): it's added, or replaces the disc's file of its path.
struct BaseExtra {
    std::string path;               // "STREAM/STR3E.BIN"
    std::string iso;                // a disc image it's on (at lsn, size bytes), or
    uint32_t lsn = 0, size = 0;
    std::filesystem::path host_file; // a file on this machine
};
// IMOQ_BASE_ROUNDTRIP=1: the base build unpacks DATA.BIN and the sound archive to the tree and
// checks each repacks as the disc has it (the tools' test); otherwise members are only listed.
bool base_roundtrip();
int write_base(const std::filesystem::path& tree, const std::filesystem::path& out, const std::vector<BaseExtra>& extras = {}, std::string* why = nullptr);
// The layout write_base writes (imoq-base.json's "format"); bump it when that changes, and a base
// archive written before is built again (from the disc images) instead of read. 2: the four
// volumes' (an archive built from Infection's disc alone is 1, and can't run this game).
constexpr int kBaseFormat = 2;
// An archive's recorded format (0: none or unreadable).
int base_format(const std::filesystem::path& archive);

// The patchers with their edits given (mods: every file of a mod is an edit; the asset overlay's
// patch_text/patch_streams/patch_sound find theirs by date): TEXT units by name -> their JSON file,
// STREAM sources ("STR1.BIN/str0001e.tmp", as streams.json names them) and sound banks by name ->
// their folder (or a STREAM member's path without .bin). The manifests are streams.json's and
// SNDDATA.json's.
int patch_text_with(const std::map<std::string, std::filesystem::path>& units);
int patch_streams_with(const Json& manifest, const std::map<std::string, std::filesystem::path>& sources);
int patch_sound_with(const Json& manifest, const std::map<std::string, std::filesystem::path>& banks);

// Mods (mods.cpp): the folders and archives in `mods` mounted over what's mounted, in their load
// order (mods/load_order.txt); the count. Then, once the asset overlay is over them and the edited
// members are packed, the tables and banks they change patched (`base_id` names the game data, for
// the indexes made from it); the count of edits.
// `server`: a server's mods to play with (host/server_mods.h), under the player's own, of which those with
// files that must match are left out.
struct ServerMods {
    std::vector<std::filesystem::path> folders;
    std::vector<std::string> names;
};
int mods_mount(const std::filesystem::path& mods, const ServerMods& server = {}, bool own = true);
int mods_patch(const std::filesystem::path& assets_dir, const std::string& base_id);

// A character swap as a mod folder (mods.cpp): the unpacked CCS folder `donor` copied to
// MOD/DATA/DATA.BIN/<target> ("spc/CTU1BODY.CCS"), its names' prefix (its animations', "ctu2")
// renamed to the target's ("ctu1"), so the game finds them as the target's. The count of files.
int make_swap_mod(const std::filesystem::path& donor, const std::string& target, const std::filesystem::path& mod);

// A gzip member (with a stored file name, as DATA.BIN's) decompressed (archive.cpp); throws.
std::vector<uint8_t> gunzip_bytes(const std::vector<uint8_t>& member);

// DATA.BIN's CCS files from the mounted game data (the base archive) unpacked into
// OUT/DATA/DATA.BIN/<category>/<name>/ (an unpacked tree's, a mod folder's, layout), for a Blender
// export: `what` one file ("spc/CTU1BODY.CCS"), a category ("spc") or "all". A folder that's there
// already is left as it is. The folders (mods.cpp).
std::vector<std::filesystem::path> unpack_from_game_data(const std::string& what, const std::filesystem::path& out);

// The mod list (mods.cpp), for the overlay's Mods window: every mod in the mods folder in load
// order, on or off, what it changes and whether this session loaded it; saved back to
// load_order.txt (applied at the next launch).
struct ModEntry {
    std::string name, kind; // ("folder", "zip (packed files)", "zip (folder layout)")
    bool enabled = true, loaded = false;
};
void mods_set_folder(const std::filesystem::path& dir);
// Whether an archive is a mod, by what's in it, and the one folder its files are all in ("my-mod/", or empty).
bool mod_archive(const ps2::ZipReader& zip, std::string* prefix);
std::filesystem::path mods_folder();
std::vector<ModEntry> mods_list(bool inspect_archives = false);
std::vector<std::string> mods_loaded();
std::vector<std::pair<std::string, std::filesystem::path>> mods_loaded_folders(); // (the loaded mods in the folder layout: name in mods/, files)
std::vector<std::filesystem::path> mods_folders(); // (the mounted mods' folders, in load order: archives' unpacked copies; port/ps2/loc_load.cpp reads their LANG/)
bool encode_game_text(const std::string& utf8, std::string* out); // (text.cpp: UTF-8 with raw byte escapes)
std::string decode_game_text(const std::string& game);             // (and back)
bool mods_save(const std::vector<ModEntry>& mods);

// What the mods change, by how it matters online (content.cpp; docs/online.md: mods). Shared: the
// world, the story and the gameplay tables, which players in a session must agree on (the content
// fingerprint covers them); visual: what's only looked at (characters, equipment, effects: a
// player's own character's goes to the others as a shared look, looks.h); personal: interface, voices, sound,
// movies, wording; ignored: files the game doesn't read.
enum class ModClass { Ignored, Shared, Visual, Personal };
ModClass mod_class(const std::string& path); // a file by its path in a mod ('/' separated, any case)
void content_reset();
void content_add_folder(const std::string& name, const std::filesystem::path& folder);
void content_add_zip(const std::string& name, const ps2::ZipReader& zip);
// Something that changes the game in ways not looked into (the --assets overlay): it counts as
// shared, by the token (other players match it only with the same).
void content_add_opaque(const std::string& name, const std::string& token);
struct ContentId {
    std::string fingerprint;               // the base and the shared files of the mods, in load order
    std::vector<std::string> shared_mods;  // the mods with shared files (named when sessions differ)
    std::vector<std::string> visual_mods;  // the mods that change looks
};
ContentId content_id();
// The fingerprint this game would have with these mods' folders, in order, and no others.
std::string content_id_with(const std::vector<std::filesystem::path>& folders);

// A picture's ink levels (0-15, the fonts' 4 bits): an indexed PNG's entries through their colours'
// brightness and alpha, any other PNG's pixels likewise. False when it isn't a readable PNG.
bool png_levels(const std::filesystem::path& path, int* w, int* h, std::vector<uint8_t>* levels);

// The English font sheets and spacing a mod or the asset folder edits (FONT/ef12x20.png,
// ef8x16.png, spacing.json: the topmost layer's), written into the game's after the executable's
// own are loaded. The count of files applied.
int patch_fonts(const std::filesystem::path& assets_dir);

// A PNG file's bytes as RGBA pixels (top row first; an indexed one through its palette). False, and
// why in *error, when it isn't a PNG this reads (interlaced ones aren't).
bool png_rgba(const std::vector<uint8_t>& data, int* w, int* h, std::vector<uint8_t>* rgba, std::string* error);

// png.write_indexed: one byte per pixel, top row first; the palette's entries RGBA.
void write_png_indexed(const std::filesystem::path& path, int w, int h, const std::vector<uint8_t>& indices, const std::vector<std::array<uint8_t, 4>>& palette);

// Shared looks (looks.cpp; docs/online.md: mods): a CCS file's chunks as the asset tools walk
// them (offset, kind, end; throws when one runs past the end or bytes follow the last), and
// whether a model chunk's payload (after its 8-byte chunk header) has the same layout as another's:
// the same size, parts, counts, materials, parents, bones, weights and strips, differing only in
// positions, normals, colours and texture coordinates (*why says what else differs).
struct CcsChunk {
    size_t offset;
    uint16_t kind;
    size_t end;
};
std::vector<CcsChunk> ccs_chunks(const std::vector<uint8_t>& data);

// The names inside a CCS file: its own (its Header's) and its parts' (its Index's).
struct CcsNames {
    std::string file;
    std::vector<std::string> parts;
};
CcsNames ccs_names(const std::vector<uint8_t>& data);
// Gives a packed file another name of its own, and the parts named after it (MDL_<name>, ...).
void ccs_rename(std::vector<uint8_t>& data, const std::string& to);
bool ccs_model_same_layout(const std::vector<uint8_t>& ref, const std::vector<uint8_t>& mod, std::string* why);

// A CCS file's paletted textures (8- and 4-bit), for --dump-all-textures: the first level's indices
// in memory order (as the game's texture cache decodes them: tex_dump.h keys them so), the palette
// by index (A8B8G8R8, the GS's alpha 0-128), the texture's name in the file.
struct CcsTexture {
    std::string name, palette_name;
    int w = 0, h = 0, bits = 8;
    std::vector<uint8_t> indices;
    std::vector<uint32_t> palette;
};
std::vector<CcsTexture> ccs_textures(const std::vector<uint8_t>& data, bool variants = false);
using StreamVisitor = std::function<void(const std::string&, const std::vector<uint8_t>&)>;
void Visit_Stream_Files(const StreamVisitor& visit);

// png.write_indexed: one byte per pixel, top row first; the palette's entries RGBA.
void write_png_indexed(const std::filesystem::path& path, int w, int h, const std::vector<uint8_t>& indices, const std::vector<std::array<uint8_t, 4>>& palette);
// An RGBA PNG, top row first (a 32-bit texture's image).
void write_png_rgba(const std::filesystem::path& path, int w, int h, const std::vector<uint8_t>& rgba);

// The GS pages (8 KB) a texture of this format and size takes: whole pages of its format's
// shape (32-bit 64x32, 8-bit 128x64, 4-bit 128x128), not its bytes: a 256x32 8-bit texture
// holds 8 KB but lies across two pages, its rows reaching into the second's top half.
inline int gs_texture_pages(int psm, long long w, long long h)
{
    long long pw = psm == 0x13 || psm == 0x14 ? 128 : 64;
    long long ph = psm == 0x13 ? 64 : psm == 0x14 ? 128 : 32;
    return static_cast<int>(((w + pw - 1) / pw) * ((h + ph - 1) / ph));
}

} // namespace assets
