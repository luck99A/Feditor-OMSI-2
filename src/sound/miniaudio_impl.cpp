// Single translation unit that compiles miniaudio (decoders + engine). Everything else includes
// "miniaudio/miniaudio.h" for declarations only. Encoders and procedural generators are not needed.
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4244) // vendored miniaudio: ma_uint64 -> ma_uint32 in the WAV metadata parser
#endif
#include "miniaudio/miniaudio.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
