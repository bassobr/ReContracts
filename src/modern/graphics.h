#pragma once
#include <cstdint>

// Graphics beyond the game's menu (ReContracts.ini [ReContracts]). Each is read once
// and is the original's value without the key, so the game - and every differential test - stays the original.

// DrawDistanceScale=F: the main camera's far plane - and with it the fog, a fraction of it - times F (0.1..10; 1).
float DrawDistanceScale();
// LodDistanceScale=F: the distances at which models switch to coarser levels of detail times F (0.1..10; 1).
float LodDistanceScale();
// ShadowMapSize=N: edge of the two shadow maps the casters are drawn into (128..2048, a power of two; 128).
uint32_t ShadowMapSize();
// MaxShadows=N: shadow casters drawn per frame (1..15; 8).
int32_t MaxShadows();
// ShadowDistanceScale=F: shadows cast up to 1000 x F units from the camera, faded out over 300 x F (0.1..10; 1).
float ShadowDistanceScale();

// The parsing behind them (for the self-test): a missing / unreadable / non-positive value gives `fallback`.
float GraphicsScaleOf(const char* text, float fallback);
uint32_t ShadowMapSizeOf(int value);
