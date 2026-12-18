# libvox
This filter decodes headerless Dialogic VOX files (OKI ADPCM, mono) to 16-bit
PCM, at 8000 Hz since the file does not carry its rate.

**The sampling rate is assumed, not read.** A VOX file is bare ADPCM: no
header, no magic number, no rate. The filter decodes at its `srate` option,
8000 Hz by default - what SoX assumes for a `.vox` file, and the rate of the
telephone network these files come from. Older Dialogic boards recorded at
6000 Hz: such a file plays a third too fast and too high unless `srate=6000`
is given, and a player page has no way to pass that option.

## The format and the decoder

Dialogic application note 00-1366-001, "Dialogic ADPCM Algorithm" (1988),
defines the whole format: two 4-bit codes per byte, the first sample in the
high nibble; each code a sign bit and a three-bit magnitude; a 12-bit
estimate that each code moves by a step size; a 49-entry step size table
following ss(n+1) = ss(n) * 1.1^M, which `vox_adpcm.c` builds from that
definition. There is no third-party library: the decoder is in
`vox_adpcm.c`, which does not depend on GPAC and builds natively; `dec_vox.c`
connects it to the filter graph.

The note gives the reconstructed difference as
`ss*B2 + ss/2*B1 + ss/4*B0 + ss/8` without saying how to round it. It is
computed as `((2 * magnitude + 1) * ss) >> 3`, the exact sum truncated once,
which is also what the encoders that write VOX files reconstruct. Truncating
each term separately is not a rounding detail: an ADPCM decoder accumulates
its differences, and that variant drifts to -3.7 dB SNR on the test signal.

The file is decoded block by block as it arrives, the ADPCM state carried
from one block to the next. Two other kinds of file commonly named `.vox` -
MagicaVoxel models (`VOX `) and RIFF/WAVE files - are refused with a message
rather than played as noise.

## Verification

On 10 s of music at 8 kHz mono, encoded by SoX 14.4.2: 80000 samples, **0
differing** from SoX's decoder (`sox -t vox`) and from ffmpeg's
`adpcm_ima_oki`, and from the same `vox_adpcm.c` built natively and fed in
uneven pieces. Against the audio before encoding: 20.9 dB SNR, what 4-bit
ADPCM of a 12-bit signal gives.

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

Once built, you can use and distribute libvox_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.
