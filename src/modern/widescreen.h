#pragma once
#include <cstdint>

// Widescreen: Hor+ field of view and HUD scaling, settings in ReContracts.ini. Without
// them every function here leaves the game's values alone (the original).
//
// The game shows a 4:3 view: its cameras' field of view is the horizontal one, the projection (0x5e6340) makes the
// vertical one 3/4 of it (the renderer's vf57 corrects for the monitor) and so stretches the picture on wider screens.
// FovMode=auto keeps the vertical view of 4:3 and widens the horizontal one with the aspect (Hor+): vf57 says square
// pixels (1), each perspective camera's field of view is widened for its rectangle (culling, projection and the HUD's
// placement all follow it), level-of-detail keeps the 4:3 one, and letterboxed cameras keep their 4:3 picture height
// with thinner bars (none from their 4:3 band's aspect on, e.g. 16:9 for the usual 0.125 bars).

// FovMode=auto (default original).
bool WidescreenHorPlus();
int WidescreenExchangeHorPlus(int mode);  // (self-tests: 1 / 0 forced, -1 the ini again; returns the previous)

// The Hor+ view of a perspective camera drawn into a width x height rectangle: `fov` (radians, horizontal) widened
// so the vertical view is the 4:3 one; `zoom` is the picture's height over width as the camera has it at 4:3 (its
// vf88), `shown` the same of the area it shows now (vf86). k = max(1, 3/4 (width/height) zoom/shown) x scale.
struct HorPlusView {
    float fov;   // the widened field of view
    float zoom;  // the projection's vertical scale: `shown`
    float lod;   // the field of view for the level of detail: `fov` x scale only (pixel sizes as at 4:3)
};
HorPlusView HorPlus(float fov, float zoom, float shown, float width, float height, float scale);

// FovScale=<percent> (default 100): the Hor+ view's tangent scaled (more or less of the scene on every side).
float WidescreenFovScale();

// Camera vf97 (ZCAMERA 0x4378e0: its cull planes, scale +0x54, aspect +0x3c for `width` x `height`) as CameraVisibility
// calls it - with Hor+ given the widened field of view and the area's zoom; the camera's own +0x58 / +0x17c are kept.
void WidescreenSetView(uint8_t* camera, uint32_t nearBits, uint32_t farBits, int32_t width, int32_t height, float aspect);
// Frustum::FromCamera's Hor+ part: the frustum's field of view (+0x104) and zoom (+0x124) from the camera (+0x58,
// vf88 zoom, the area at +0x114, its last rectangle +0x4c / +0x50). Perspective cameras only.
void WidescreenFrustum(uint8_t* frustum, const uint8_t* camera);
// TraverseRooms' level-of-detail tangent tan(fov / 2) of a frustum: with Hor+ the one before the widening (pixel
// sizes as at 4:3): over max(1, 3/4 of the frustum's aspect +0x110).
double WidescreenLodTangent(const uint8_t* frustum, double tangent);
// ZCAMERA::Load's letterbox: with Hor+ (and a screen that is not 4:3) the bars for the 4:3 bars `bar43` on a
// width x height screen (the band keeps its 4:3 aspect while it fits, else no bars); false: as the original.
bool WidescreenLetterbox(float bar43, int32_t width, int32_t height, float* bar);

// HudScale=<percent>|auto (default 100; auto: the screen height / 768, from 1.05 on): menus and HUD that much larger.
// The 2D cameras' picture (menus, the cursor: perspective cameras with flag 0x200000 and 45 degrees) is zoomed about the middle of
// the screen (projection only - the pixel conversions keep the unzoomed camera), their objects outside the centred
// 640 x 480 block keep their edge (WidescreenGuiAnchor); the HUD (ZOnScreenDisplay, drawn by the game camera) is laid
// out on a screen that much smaller.
float WidescreenHudScale();
// The viewport of a 2D camera under HudScale (its area: ZCAMERA vf86's {x, y, w, h}, fractions of the screen) when it
// draws into part of the screen (a menu's list, its own camera): s times as large about the middle - where the zoomed
// menu has that part; its picture, laid out for its area, scales with it (WidescreenFrustum leaves its field of view).
// The game keeps the area (the list lays its rows out in it). False, `area` as it was: no HudScale, no flat 2D
// camera, the whole screen, or the larger viewport past the screen's edge (zoomed by the field of view as before).
bool WidescreenZoomArea(const uint8_t* camera, float* area);
float WidescreenExchangeHudScale(float scale);  // (self-tests: a scale instead of the setting, 0 the setting; the previous)
// A screen size (sys+0x71 / +0x75) for a layout that should see the zoomed screen (the inventory's item ring tilt):
// with HudScale size / s (rounded down), else as given.
int32_t WidescreenLayoutSize(int32_t size);
// A frame's width (ZFRAME / ZCUSTOMFRAME, pixels): with HudScale one laid out across the screen (wider than the
// 640-pixel block, e.g. the inventory's item panel, screen width - 94) keeps its margin to the right edge after the
// zoom: width - screen width x (1 - 1/s). Else as given.
int32_t WidescreenFrameWidth(int32_t width);
// ZWINDOWS::SetCursor's bounds: with HudScale the layout's part the screen shows (low .. high), else 0 .. high as given.
void WidescreenCursorRange(float* low, float* highX, float* highY);

// With HudScale, ZWINOBJ::Place 0x4b4660 (a 2D object's layout position, pixels of a width x height area): through a
// frustum whose projection is zoomed (z = 1 / (2 m_scale tan(fov / 2)), the 2D cameras) moved so that it keeps its
// place by its edge - left / right of the centred 640 x 480 block (above / below it) by that edge, inside it by the
// middle (no move): x' = x + (edge - middle) (1/z - 1); the cursor (and objects up to three levels under it) is not
// moved, the windows' hit test asks about its layout position. The HUD's parts (drawn with the HUD by the game camera,
// unzoomed; glyphs keep their pixel size there) are put where the larger HUD has them: x' = edge + s (x - edge).
void WidescreenGuiAnchor(const void* object, const void* frustum, float* position, float width, float height);
void GuiAnchor(double zoom, float* position, float width, float height);  // (the zoomed cameras' move)
void HudZoom(float scale, float* position, float width, float height);    // (the HUD parts' place)
void WidescreenCursorObject(const void* geom);  // (ZWINDOWS::SetCursor: its cursor geom)
// ZOnScreenDisplay::Init: its parts (WeaponAmmo, ActionDisplay, InfoDisplay, two texts; null ones skipped).
void WidescreenHudParts(void* const* parts, int count);
// A point of the HUD's smaller layout screen (width x height, HudScale) as a point of the real layout with the same
// edge (for a part's place given by the HUD, e.g. the action display's): + edge x (s - 1).
void WidescreenHudToLayout(float* x, float* y, float width, float height);
void HudToLayout(float scale, float* x, float* y, float width, float height);  // (its arithmetic)
void GuiAnchor(double zoom, float* position, float width, float height);  // (its arithmetic, for a known zoom)

// Debug: `WidescreenTrace=<bits>`: 1 each camera a view draws (once per camera and change), 2 each 2D object's first
// placement (ZWINOBJ::Place: position, area, its frustum's zoom), 4 the menu cursor (ZWINDOWS::SetCursor: position
// and what it is over, on change).
void WidescreenTracePlace(const void* object, const float* position, float width, float height, const void* frustum);
void WidescreenTraceCursor(const float* cursor, uint32_t result);
void WidescreenTraceCamera(const uint8_t* camera, int32_t width, int32_t height, float aspect);
