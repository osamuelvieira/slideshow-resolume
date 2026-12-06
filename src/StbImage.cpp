// Single translation unit holding the stb_image implementation.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_TGA
// On Windows, interpret paths as UTF-8 so file names with accents ("Avisos/ação.png") open correctly.
#define STBI_WINDOWS_UTF8
#include <stb_image.h>
