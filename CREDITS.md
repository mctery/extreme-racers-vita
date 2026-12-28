# Credits

- The recompiler and the Windows runtime come from [UG1VITA](https://github.com/NDRWhun/UG1VITA) by NDRWhun (MIT, [licence](port/LICENSE.ug1vita)).
- The recompiler reads Windows programs with pefile ([licence](port/recompiler/disasm/LICENSE.pefile)).
- JPEG files are read with [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) ([licence](port/src/third_party/jpeg/LICENSE.md)). This software is based in part on the work of the Independent JPEG Group.
- The game's archive is unpacked with [libdeflate](https://github.com/ebiggers/libdeflate) 1.24 (MIT, [licence](port/src/third_party/libdeflate/COPYING)).
- GameTop's installer is unpacked with the LZMA decoder of the [LZMA SDK](https://www.7-zip.org/sdk.html) by Igor Pavlov, from 7-Zip 26.06 (public domain). How Inno Setup stores its files, and its filter for x86 calls, were learnt from [innoextract](https://constexpr.org/innoextract/) by Daniel Scharrer (zlib licence).
- Music is played with [libopenmpt](https://lib.openmpt.org) 0.8.11 (BSD).
- OGG sounds are decoded with stb_vorbis (public domain).
- The font of messages on the screen is Aileron (CC0).
- Built with [VitaSDK](https://vitasdk.org), tested with [Vita3K](https://vita3k.org), analysed with [Ghidra](https://ghidra-sre.org) and capstone.
