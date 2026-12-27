#pragma once

#if defined(ANDROID)

// The touch HUD of the launcher. The geometry comes from Java in units of
// the screen (0..1 for the centres, the radii in units of the width), and
// the textures are the ones of the Black Russia interface itself:
// hud2_sprint for the button of running and jumping, hud2_movebg and
// hud2_movestick for the joystick.
void TouchHudState(bool stick, float scx, float scy, float kx, float ky, float kr,
                   bool pressed, float bx, float by, float br);
void DrawTouchHud(void);

#endif
