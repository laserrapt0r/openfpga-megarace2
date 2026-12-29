# FPGA build

| File | What it is | SHA-256 |
|---|---|---|
| `mr25.rbf_r` | bitstream | `2b675d9e4bbf5f54a201c366b3fb9aae410c453a01c8dd05ca9b980e81cafcfd` |
| `os.bin` | openfpgaOS 1.0.0, built together with this bitstream | `d99c6b89aa7cb9f172ed2b128b63acf5c42e9c91b58d9a9907553552806a4204` |
| `openfpgaCore-1.0.0-mr25.patch` | all changes to the source | |

Both are a modified build of [openfpgaCore 1.0.0](https://github.com/openfpgaOS/openfpgaCore) (commit `07c39cc`).
They belong together: the bitstream contains the matching boot code. `video.json` of the core must match as well.

## Changes

- CPU as in `os25`, with a larger branch predictor (1024 branch targets, 16384 counters)
- GPU without perspective, depth buffer and column lists; this game does not use them
- picture size 640 x 400 in scaler slot 5, instead of 400 x 300

## Building

    git clone --recursive https://github.com/openfpgaOS/openfpgaCore && cd openfpgaCore
    git checkout 07c39cc && git submodule update --init --recursive
    git apply <this folder>/openfpgaCore-1.0.0-mr25.patch
    make full VARIANT=rr25

openfpgaCore describes the tools it needs. At 95 MHz the timing closes with the seed in `seeds/rr25.seed`
(worst setup slack 0.174 ns, hold 0.014 ns).

## License

openfpgaCore is Apache-2.0 and contains parts by others under their own licenses, see
[../docs/openfpgaCore_NOTICE.txt](../docs/openfpgaCore_NOTICE.txt) and
[../docs/openfpgaCore_LICENSES.txt](../docs/openfpgaCore_LICENSES.txt). The PlayStation controller
interface by Katsumi Degawa in it is free for non-commercial use only. New files in the patch carry their license in the header.
