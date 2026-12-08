# libvgmstream
This filter decodes the audio of hundreds of video game formats (BRSTM, BCSTM, BFSTM, DSP, ADX, HCA, VAG, AT9, XWB and many more) using vgmstream, with its built-in decoders only. Loops are ignored: each file plays once.

Formats whose decoder vgmstream takes from an external library (MPEG via
mpg123, Vorbis, FFmpeg-backed codecs such as ATRAC3/XMA/Opus, CELT, Speex) are
not built in: such files are routed to this filter by their extension, then
fail to open. Extensions that
another Bevara filter already handles (caf, oga, spc, vgm, …) are left to it.

## Requirements

[CMake](https://cmake.org/) is used as a build system. To install it, follow
[Debian build instructions](developing_in_debian.md).

[Emscripten SDK](https://emscripten.org/) is required for building
WebAssembly artifacts. To install it, follow the
[Download and Install](https://emscripten.org/docs/getting_started/downloads.html)
guide:

```bash
cd $OPT

# Get the emsdk repo.
git clone https://github.com/emscripten-core/emsdk.git

# Enter that directory.
cd emsdk

# Download and install the latest SDK tools.
./emsdk install latest

# Make the "latest" SDK "active" for the current user. (writes ~/.emscripten file)
./emsdk activate latest
```

## Building the accessor

```bash
# Setup EMSDK and other environment variables. In practice EMSDK is set to be
# $OPT/emsdk.
source $OPT/emsdk/emsdk_env.sh

# Assuming you are in the root level of the cloned repo :
emcmake cmake .
emmake make
```

Once built, you can use and distribute libvgmstream_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.
