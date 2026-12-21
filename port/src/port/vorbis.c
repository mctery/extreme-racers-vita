// stb_vorbis (public domain, from the libopenmpt package) with the functions that decode a whole file from memory. libopenmpt
// brings its own copy without them, so the names shared with it are changed here.
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define stb_vorbis_close er_vorbis_close
#define stb_vorbis_get_info er_vorbis_get_info
#define stb_vorbis_get_comment er_vorbis_get_comment
#define stb_vorbis_get_error er_vorbis_get_error
#define stb_vorbis_get_sample_offset er_vorbis_get_sample_offset
#define stb_vorbis_get_sample_offset64 er_vorbis_get_sample_offset64
#define stb_vorbis_get_playback_sample_offset er_vorbis_get_playback_sample_offset
#define stb_vorbis_get_playback_sample_offset64 er_vorbis_get_playback_sample_offset64
#define stb_vorbis_get_file_offset er_vorbis_get_file_offset
#include "../../../tools/libopenmpt-src/vita/include/stb_vorbis/stb_vorbis.c"
