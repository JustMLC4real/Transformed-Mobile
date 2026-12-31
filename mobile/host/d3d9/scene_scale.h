#pragma once

// Works out how large the next frames' 3D scene is to be. After each frame.
void StepSceneScale();

// Another fixed size, in percent, from the next frame on (the device test).
void SetSceneScale(int percent);
