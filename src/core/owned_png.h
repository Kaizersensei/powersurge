// Shared nonfatal PNG decoder; caller retains the file. Signed: President.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#include "image.h"
image_t* image_try_load_owned_png_file(ALLEGRO_FILE*,unsigned max_pixels,bool memory,char* error,unsigned capacity);
#ifdef __cplusplus
}
#endif
