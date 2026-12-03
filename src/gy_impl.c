/* gy_impl.c: GUICy (third_party\guicy.h, the user's own C GUI library), compiled once on its own and without our
   warnings, as nk_impl.c does for Nuklear. It draws voxup's window when the GUICy face is chosen (voxup --face guicy,
   or voxup.ini face = guicy; pick\gy_face.c). The CPU renderer only: GUICY_GPU is not defined, so no video card is used.
   Version: third_party\VERSIONS.txt */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define GUICY_IMPLEMENTATION
#include "third_party/guicy.h"
