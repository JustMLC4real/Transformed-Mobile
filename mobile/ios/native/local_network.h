// iOS only lets an app reach the devices in the player's own network when the player allows it, and asks that by itself.
#pragma once

// Has iOS ask it now, when it hasn't yet; else it would be in the middle of looking for others, who aren't found then.
void AskForLocalNetwork();
