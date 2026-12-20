/* stb_image implementation for the HD art pack (public domain, see
   stb_image.h); PNG, and JPEG for textures inside 3D models (hd3d.c);
   its own compile unit so its warnings stay here */

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_FAILURE_USERMSG
/* refuse huge images before decoding them */
#define STBI_MAX_DIMENSIONS 4096
#include "stb_image.h"

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
