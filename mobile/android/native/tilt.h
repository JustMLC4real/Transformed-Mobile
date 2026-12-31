// Steering by tilting the device: what the app has to know and tell about it. Only in the app.
#pragma once

void SetPictureTurns(int quarterTurns); // how far the picture is turned from the device's own upright
bool SteersByTilting();                 // whether the game steers by it now
