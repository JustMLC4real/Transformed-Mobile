Loads a graphics driver of the player's own instead of the device's (android/native/player_driver.cpp). Both parts are as they
were made, except that the second is in a folder of the first:

- libadrenotools, https://github.com/hrydgard/libadrenotools, commit 8e71ddf1370719d814fb795666ac747ac9f77149, by Billy Laws
  and others. Only what loads a driver; its hooks for files and memory of Qualcomm's own driver are not built.
- linkernsbypass, https://github.com/hrydgard/liblinkernsbypass, commit 6b3451824a4cc7a2859f3b2306661987d522c5e6.

This fork looks into Android's linker only once a driver is asked for, and not at every start of the app.
Both have the BSD-2-Clause licence (LICENSE and linkernsbypass/LICENSE).
