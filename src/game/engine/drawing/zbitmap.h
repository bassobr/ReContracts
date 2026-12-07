#pragma once
#include <cstdint>

// ZBitmap and its formats (RTTI names; code 0x62f940..0x632640, file unknown): a named, mip-mapped image whose levels
// are {size, width, height, owned, data}. The base keeps the levels, name and flags and does the format-independent
// work (copying from another bitmap level by level, box-filtered mip chains, (de)serialisation, Xbox swizzling); the
// formats (ZBitmap32 'RGBA', ZBitmapPal 'PALN', ZBitmapPalOpac 'PALO', ZBitmapDXT1, ZBitmapDXT3) read pixels out as
// 32-bit (vf4), write them into a renderer surface (vf5) and take a level of 32-bit pixels (vf28).
//
// The vtables stay the game's: these are non-virtual reimplementations of the slots, and calls between slots go
// through the object's vtable as in the original.
#pragma pack(push, 1)
struct BitmapLevel {
    int32_t m_size;    // bytes
    int32_t m_width;   // 0x04
    int32_t m_height;  // 0x08
    uint8_t m_owned;   // 0x0c
    uint8_t m_0d[3];
    uint8_t* m_data;   // 0x10
};
static_assert(sizeof(BitmapLevel) == 0x14, "BitmapLevel layout");

// What the renderer passes to vf5: a region of a level and the surface it goes to.
struct BitmapSurface {
    int32_t m_x, m_y, m_width, m_height;
    int32_t m_pitch;         // 0x10: bytes per row
    uint32_t m_masks[4];     // 0x14: r, g, b, a
    int32_t m_bits;          // 0x24: 16, else 32
    uint8_t m_invertAlpha;   // 0x28
    uint8_t m_29[3];
    uint8_t* m_pixels;       // 0x2c
};

// Channel masks to 8-bit values and on to other masks (0x615d20 and inlined copies).
struct PixelConverter {
    uint32_t m_from[4];        // r, g, b, a
    int32_t m_fromShift[4];    // 0x10: the mask's lowest bit
    int32_t m_fromWiden[4];    // 0x20: 8 minus its width
    uint32_t m_to[4];          // 0x30
    int32_t m_toShift[4];      // 0x40
    int32_t m_toNarrow[4];     // 0x50
    void Analyse();                                   // both mask sets (inlined in the original)
    void AnalyseSet(uint32_t* masks);                 // 0x615dc0: one set {masks, shifts, widths}; `this` unused
    uint32_t Convert(uint32_t pixel, uint8_t invertAlpha);  // 0x615d20
};

struct ZBitmap {
    void* m_vtable;          // 0x72d23c
    uint32_t m_format;       // 0x04: FourCC
    int32_t m_width;         // 0x08
    int32_t m_height;        // 0x0c
    int32_t m_levelCount;    // 0x10
    BitmapLevel* m_levels;   // 0x14
    const char* m_name;      // 0x18
    uint32_t m_1c;           // 0x1c
    uint32_t m_20;           // 0x20
    uint32_t m_24;           // 0x24
    uint8_t m_nameOwned;     // 0x28
    uint32_t m_29;           // 0x29

    ZBitmap* Construct(uint32_t format);                       // 0x62f980
    void Destruct();                                           // 0x62fb10
    ZBitmap* DeletingDestruct(uint32_t flags);                 // vf0 0x62fad0
    void CopyFrom(ZBitmap* source, uint8_t mipmapped);         // vf3 0x62fdb0
    void SetName(const char* name);                            // vf6 0x62fb80: copied; null: ""
    int32_t SerializedSize();                                  // vf15 0x630160
    uint8_t* Serialize(uint8_t* out);                          // vf16 0x6301b0: returns the end
    const uint8_t* Deserialize(const uint8_t* in);             // vf17 0x6302b0: keeps pointers into the buffer
    BitmapLevel* Level(int32_t index);                         // vf14 0x62fa60
    int32_t MipCount(uint32_t width, uint32_t height, uint8_t mipmapped);  // vf22 0x62f940
    void SetLevel(uint8_t* data, int32_t size, int32_t width, int32_t height, int32_t level, uint8_t copy);  // vf23 0x62fd00
    void SetLevelCount(int32_t count);                         // vf24 0x62fc20
    void SetSize(int32_t width, int32_t height, uint8_t mipmapped);  // vf25 0x62fcc0
    void Swizzle();                                            // vf26 0x632360: every level, 32-bit pixels
    void BuildMips(int32_t level, int32_t width, int32_t height, const uint32_t* pixels);  // vf27 0x62ff40
};
static_assert(sizeof(ZBitmap) == 0x2d, "ZBitmap layout");

// The Xbox texture swizzle's bit masks for x, y and z (0x632480).
struct SwizzleMasks {
    int32_t m_width, m_height, m_depth;
    uint32_t m_x, m_y, m_z;   // 0x0c
    uint32_t m_18[3];
    void Init(int32_t width, int32_t height, int32_t depth);
};

struct ZBitmap32 : ZBitmap {  // 'RGBA', vtable 0x72d3dc
    ZBitmap32* Construct();                                    // 0x630de0
    // 0x630e40: one level converted from pixels with the given channel masks (alpha optionally inverted).
    ZBitmap32* ConstructFrom(const uint32_t* pixels, int32_t width, int32_t height, uint32_t red, uint32_t green,
                             uint32_t blue, uint32_t alpha, uint8_t invertAlpha);
    void Read(uint32_t* out, int32_t x, int32_t y, int32_t width, int32_t height, int32_t pitch, int32_t level);  // vf4 0x6310e0
    void Write(BitmapSurface* surface, int32_t level);         // vf5 0x631150
    void WriteLevel(int32_t level, int32_t width, int32_t height, const uint32_t* pixels);  // vf28 0x6313e0: copied
};
struct ZBitmapPal : ZBitmap {  // 'PALN', vtable 0x72d2bc: 8-bit indices into 32-bit colours
    uint32_t* m_palette;        // 0x2d
    uint8_t m_paletteOwned;     // 0x31
    int32_t m_paletteCount;     // 0x32

    ZBitmapPal* Construct();                                   // 0x6303d0
    ZBitmapPal* ConstructFormat(uint32_t format);              // 0x630440
    // 0x630470: one level of indices (copied) and the palette converted from the given masks.
    ZBitmapPal* ConstructFrom(const uint8_t* indices, int32_t width, int32_t height, const uint32_t* colours, int32_t count,
                              uint32_t red, uint32_t green, uint32_t blue, uint32_t alpha, uint8_t invertAlpha);
    void Destruct();                                           // 0x630610
    void Unsupported(uint32_t, uint32_t);                      // vf3 0x630670: the int3 handler
    void Read(uint32_t* out, int32_t x, int32_t y, int32_t width, int32_t height, int32_t pitch, int32_t level);  // vf4 0x6307a0
    void Write(BitmapSurface* surface, int32_t level);         // vf5 0x630860
    int32_t SerializedSize();                                  // vf15 0x630710
    uint8_t* Serialize(uint8_t* out);                          // vf16 0x630730
    const uint8_t* Deserialize(const uint8_t* in);             // vf17 0x630770
    void Swizzle();                                            // vf26 0x632500: 8-bit
    void SetPalette(uint32_t* colours, int32_t count, uint8_t copy);  // vf33 0x630690
};
static_assert(sizeof(ZBitmapPal) == 0x36, "ZBitmapPal layout");

struct ZBitmapPalOpac : ZBitmapPal {  // 'PALO', vtable 0x72d34c: plus one alpha byte per pixel
    uint8_t* m_alpha;           // 0x36
    uint8_t m_alphaOwned;       // 0x3a

    ZBitmapPalOpac* Construct();                               // 0x630ae0
    // 0x630b50: as ZBitmapPal's, with the alpha bytes stored inverted.
    ZBitmapPalOpac* ConstructFrom(const uint8_t* indices, int32_t width, int32_t height, const uint32_t* colours, int32_t count,
                                  const uint8_t* alpha, uint32_t red, uint32_t green, uint32_t blue, uint32_t alphaMask,
                                  uint8_t invertAlpha);
    void Destruct();                                           // 0x630c10
    void Read(uint32_t* out, int32_t x, int32_t y, int32_t width, int32_t height, int32_t pitch, int32_t level);  // vf4 0x630d40
    int32_t SerializedSize();                                  // vf15 0x630c70
    uint8_t* Serialize(uint8_t* out);                          // vf16 0x630ca0
    const uint8_t* Deserialize(const uint8_t* in);             // vf17 0x630d00
};
static_assert(sizeof(ZBitmapPalOpac) == 0x3b, "ZBitmapPalOpac layout");

// DXT1 ('DXT1', vtable 0x72d45c) and DXT3 ('DXT3', vtable 0x72d4dc): levels padded to 4x4 blocks, compressed with
// the block compressor (zdxtcompress.h; DXT1 picks the transparent mode when any pixel's alpha is below 128) and
// decoded to ARGB (DXT1 with alpha 255 or transparent black, DXT3 with the 4-bit alpha on top) for vf5.
struct ZBitmapDXT1 : ZBitmap {
    ZBitmapDXT1* Construct();                                  // 0x631410
    void WriteLevel(int32_t level, int32_t width, int32_t height, const uint32_t* pixels);  // vf28 0x631470
    void DecodeBlock(uint32_t* out, const uint8_t* block, int32_t pitch);                  // 0x631620
    void DecodeLevel(uint32_t* out, int32_t level);            // 0x631830: padded width as pitch
    void Write(BitmapSurface* surface, int32_t level);         // vf5 0x6318e0
};

struct ZBitmapDXT3 : ZBitmap {
    ZBitmapDXT3* Construct();                                  // 0x631bb0
    void WriteLevel(int32_t level, int32_t width, int32_t height, const uint32_t* pixels);  // vf28 0x631c10
    void DecodeBlock(uint32_t* out, const uint8_t* block, int32_t pitch);                  // 0x631dd0
    void DecodeLevel(uint32_t* out, int32_t level);            // 0x631fe0
    void Write(BitmapSurface* surface, int32_t level);         // vf5 0x632090
};
#pragma pack(pop)
