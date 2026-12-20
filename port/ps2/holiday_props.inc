// Made by tools/make_holiday_set.py: each .glb in port/holiday, its texture's key (tex_dump.h) and
// where in the file its full-size PNG is.
extern const unsigned char imoq_holiday_tree[]; // (the build's, from port/holiday/tree.glb)
extern const unsigned char imoq_holiday_bigtree[]; // (the build's, from port/holiday/bigtree.glb)
extern const unsigned char imoq_holiday_wreath[]; // (the build's, from port/holiday/wreath.glb)
extern const unsigned char imoq_holiday_lights[]; // (the build's, from port/holiday/lights.glb)
extern const unsigned char imoq_holiday_snowman[]; // (the build's, from port/holiday/snowman.glb)
constexpr struct {
    unsigned long long key;
    const unsigned char* glb;
    unsigned int at, size;
} kHolidayProps[] = {
    { 0x6669dfcb1a3d7f05ull, imoq_holiday_tree, 118228, 854770 },
    { 0x30027fa5fe23feafull, imoq_holiday_bigtree, 211632, 2866078 },
    { 0x877a10c55fe6f817ull, imoq_holiday_wreath, 48988, 645654 },
    { 0xef57d30b5e47218dull, imoq_holiday_lights, 187556, 247113 },
    { 0xe9c4c8d9d49c7741ull, imoq_holiday_snowman, 102236, 352383 },
};
