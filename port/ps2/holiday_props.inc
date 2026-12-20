// Made by tools/make_holiday_set.py: each .glb in port/holiday, its texture's key (tex_dump.h),
// the crisis towns' (the hat: Grandpa's), and where in the file its full-size PNG is.
extern const unsigned char imoq_holiday_tree[]; // (the build's, from port/holiday/tree.glb)
extern const unsigned char imoq_holiday_bigtree[]; // (the build's, from port/holiday/bigtree.glb)
extern const unsigned char imoq_holiday_wreath[]; // (the build's, from port/holiday/wreath.glb)
extern const unsigned char imoq_holiday_lights[]; // (the build's, from port/holiday/lights.glb)
extern const unsigned char imoq_holiday_post[]; // (the build's, from port/holiday/post.glb)
extern const unsigned char imoq_holiday_snowman[]; // (the build's, from port/holiday/snowman.glb)
extern const unsigned char imoq_holiday_snowbeast[]; // (the build's, from port/holiday/snowbeast.glb)
extern const unsigned char imoq_holiday_hat[]; // (the build's, from port/holiday/hat.glb)
extern const unsigned char imoq_holiday_aurahat[]; // (the build's, from port/holiday/aurahat.glb)
constexpr struct {
    unsigned long long key, second;
    const unsigned char* glb;
    unsigned int at, size;
} kHolidayProps[] = {
    { 0x6669dfcb1a3d7f05ull, 0x01a3d5665e608a29ull, imoq_holiday_tree, 118228, 854770 },
    { 0x30027fa5fe23feafull, 0xe061973e13231f27ull, imoq_holiday_bigtree, 211632, 2866078 },
    { 0x877a10c55fe6f817ull, 0x1057ac83a38b6644ull, imoq_holiday_wreath, 48988, 645654 },
    { 0xef57d30b5e47218dull, 0x3e6180220c9afd57ull, imoq_holiday_lights, 187556, 247113 },
    { 0x83abeb26f08d7645ull, 0xb2ca09327a14ba95ull, imoq_holiday_post, 119652, 730332 },
    { 0xe9c4c8d9d49c7741ull, 0x2ccd42afe583a636ull, imoq_holiday_snowman, 102236, 352383 },
    { 0xf9d24475955fab02ull, 0x557db68bc389643eull, imoq_holiday_snowbeast, 198596, 906880 },
    { 0x4cf056738e43bae9ull, 0x45f4138d6affbd01ull, imoq_holiday_hat, 101824, 791905 },
    { 0x4c718919194ee398ull, 0x205b0a6cf7ea22edull, imoq_holiday_aurahat, 112740, 624497 },
};
