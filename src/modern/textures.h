#pragma once

// Texture override for community HD packs: [ReContracts] TextureOverride=1 loads Assets\Textures\<name>.png (or .tga,
// .bmp) instead of the texture the game's scene archive contains. Only colour textures are replaced; bump maps
// (flag 0x10) and animated textures (flag 0x80) keep the original. Without a matching file the original path runs.
struct ZBitmap;
struct RenderTexture;
struct IDirect3DDevice8;

// True when the override is enabled and the record is eligible (colour, not animated, within budget).
bool TextureOverrideEnabled();
// Tries to replace `record`'s texture; returns true when a file was loaded and uploaded.
bool ApplyTextureOverride(ZBitmap* bitmap, const char* name, RenderTexture* record, IDirect3DDevice8* device);
// D3DTextures::Clear released every record in [first, end) (a scene load, the end): their overrides leave the budget.
void TextureOverridesReleased(const void* first, const void* end);
