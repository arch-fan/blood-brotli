# blood-brotli

[![BloodPkg](https://bloodpkg.org/badge/arch-fan/blood-brotli.svg)](https://bloodpkg.org/pkg/arch-fan/blood-brotli/)

A Brotli ([RFC 7932](https://www.rfc-editor.org/rfc/rfc7932)) encoder in pure
[Blood](https://github.com/anomalyco/blood): no FFI and no capabilities. Blood's own
`brotli` package decompresses, and since Blood 0.0.26 it also compresses, at levels 0 to 6 and without
streams or dictionaries. This one, `brotli_encode`, only compresses.

It has the 12 levels of Google's encoder, windows from 1 KiB to 16 MiB, streams with
`flush`, and dictionaries. It passes the encoder tests of Google's brotli v1.2.1
([docs/conformance.md](docs/conformance.md)), and on the files of those tests its output is
smaller than Google's at every level, in less time and with less memory. It can also be built as a
[library for C](#use-from-c), with Google's functions.

<details>
<summary>The film: 30 seconds, with every pixel and every sound made in Blood</summary>

https://github.com/user-attachments/assets/4cf66b56-ea24-470e-9476-7085050c5113

GitHub starts it without sound. The race in it is at level 9, with v0.5.0: [the tables](#against-googles-encoder) have
the other levels.

</details>

## Install

Each version is a tag of this repository, and its [release](https://github.com/arch-fan/blood-brotli/releases) says
what is new in it:

```sh
blood pkg add github:arch-fan/blood-brotli@vX.Y.Z --name=brotli_encode
```

## Use

```blood
// Level 11 and a window of 4 MiB, the defaults.
let small = brotli_encode.compress(data)

// Another level, to a new vector or at the end of one.
let page = brotli_encode.compress_level(data, 5)
let size = brotli_encode.compress_level_into(data, 5, mut out)

// To memory that is there already: how many bytes it is, or `None` if they don't fit.
let some = brotli_encode.compress_to_slice(data, brotli_encode.EncodeOptions { level: 5 }, mut room)

// All the options.
let big = brotli_encode.compress_with_options(data, brotli_encode.EncodeOptions { level: 9, window_log: 24 })
```

Compressing cannot fail. A level over 11 or a window that is not from 10 to 24 does not compile, and
a number that is only known when the program runs has to be checked first:

```blood
let .Some(level) = brotli_encode.Level.check(config.level) else { fail BadConfig { why: "levels go from 0 to 11" } }
let page = brotli_encode.compress_level(data, level)
```

A dictionary is any text that the decoder also has, such as the previous version of a file. The
decoder needs the same one: `brotli -d -D old.js`, for example.

```blood
let dict = brotli_encode.Dict.raw_content(old)
let patch = brotli_encode.compress_with_dict(new, dict)
```

`Encoder` takes the data in pieces and appends what is ready to `out`. After a `flush`, all the
data so far can be decompressed. `finish` ends the stream and takes the encoder with it, so nothing can
come after the end. The memory it takes depends on the level, the window and the
dictionary, not on how long the stream is. If you know about how long it will be, say so in
`size_hint`: short streams take less memory then. At levels 0 and 1, pieces of 64 KB or more don't copy
from the ones before, which takes less time and memory, and a little more output.

```blood
let e = brotli_encode.Encoder.with_options(brotli_encode.EncodeOptions { level: 5 })
let out: Vec<u8> = []
e.push("hello, ", mut out)
e.flush(mut out)
e.push("world", mut out)
e.finish(mut out)
```

`push_to_slice`, `flush_to_slice` and `finish_to_slice` do the same to memory that is there already, and only what
doesn't fit goes to `out`: that takes less memory.

With a dictionary, `Encoder.with_dict(options, dict)` keeps it. To use the same one for more streams, give
each one a `dict.clone()`, which takes much less than making it again.

The names and shapes are those of `std.compress.gzip` and `std.compress.zstd`. Those two take levels and
windows out of range as the nearest one, instead of refusing them.

All the API is in [`lib.blood`](lib.blood). What is in `encoder/` is not part of it, and may change in any
version.

## Use from C

The same encoder is also a library for C, for Linux on x86-64: `lib/libblood_brotli.a`, `lib/libblood_brotli.so` and
`include/brotli/encode.h`. Each [release](https://github.com/arch-fan/blood-brotli/releases) has them in
`libblood_brotli-X.Y.Z-linux-x86_64.tar.gz`, from 0.4.0 on, and `mise run capi` builds them in `target/capi`. Those after
0.4.0 are built on GitHub Actions, which signs from which commit:

```sh
gh attestation verify libblood_brotli-X.Y.Z-linux-x86_64.tar.gz --repo arch-fan/blood-brotli
```

The functions are those of Google's `libbrotlienc`, with the same names and types, so a program that uses that one can
change to this one without changes in its code, but for what is missing here:

```c
#include <brotli/encode.h>

size_t size = BrotliEncoderMaxCompressedSize(text_size);
uint8_t* out = malloc(size);
if (!BrotliEncoderCompress(5, BROTLI_DEFAULT_WINDOW, BROTLI_DEFAULT_MODE, text_size, text, &size, out)) return 1;
```

```sh
cc app.c -Iinclude lib/libblood_brotli.a -lm -lpthread -ldl
cc app.c -Iinclude -Llib -lblood_brotli
```

It has streams too, with `BrotliEncoderCompressStream` and the rest, and any thread can use them, one at a time.
What is not as in Google's:

- There are no dictionaries, and no `BrotliEncoderEstimatePeakMemoryUsage`.
- `BrotliEncoderCreateInstance` returns `NULL` if it is given functions to get memory with. Blood can't use them, and
  a program that gives them may count on them to free it all. Pass `0, 0, 0`.
- Windows are of 24 bits at most, and larger ones are taken as 24. The mode, the block size and the distance
  parameters change nothing.
- `BrotliEncoderCompressStream` takes all of its input at once and keeps what does not fit in the output until the
  next call, so memory grows with the size of each piece.
- The input and the output can't overlap, and there can be 65,535 streams at once.
- Without memory, functions return an error, and a stream that got one can only be destroyed.

It needs a processor with AVX2 (x86-64-v3): `BLOOD_CPU=generic mise run capi` builds it for any. The `.so` needs
glibc 2.28 or later, and exports only those functions. The `.a` also has the names of Blood's runtime, so a program can't
have two static libraries made with Blood. `mise run capi-test` tests both with programs in C, and Google's
encoder with the same ones. Nobody has tried it on ARM or macOS.

## Levels

| Levels | How they work | Good for |
| --- | --- | --- |
| 0–3 | Take the last place with the same bytes, or the best of the last two at level 3, and use one code for each kind of symbol. From 2 on, they also try the next byte, and words of Brotli's own dictionary. | Data that is made and sent once |
| 4–9 | Look at more and more places, wait for better copies at the next bytes, and change the codes of the literals with the data and its context. | Pages made on request, and larger files at 7 to 9 |
| 10–11 | Look for the cheapest way to write each block, once or twice. | Files that are compressed once and sent many times |

## Against Google's encoder

Google's is the command line tool of its [brotli v1.2.1](https://github.com/google/brotli/tree/v1.2.1), built from
those sources with `zig cc` and all the optimizations for the processor it runs on
([`tools/google-brotli`](tools/google-brotli)). The one that Nixpkgs builds with GCC takes about the same. The
input is the 24 files of its tests that are not compressed, 14,805,172 bytes in all, and both use a window of 2^24.

<!-- tools/readme-tables: from here -->

Version 0.5.0 against Google's 1.2.1, on one core of an Intel Core Ultra 5 125U, on 2026-12-28:

| Level | Size | Google | Difference | Time | Google | Memory | Google |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 7203601 | 7215077 | −0.16 % | 0.0267 s | 0.0348 s | 4.0 MB | 4.3 MB |
| 1 | 6794569 | 7079390 | −4.02 % | 0.0332 s | 0.0478 s | 4.2 MB | 5.0 MB |
| 2 | 6688393 | 7805038 | −14.31 % | 0.0545 s | 0.0765 s | 16.6 MB | 21.7 MB |
| 3 | 6632699 | 7776915 | −14.71 % | 0.0548 s | 0.0817 s | 16.6 MB | 21.6 MB |
| 4 | 5228824 | 7651037 | −31.66 % | 0.0942 s | 0.150 s | 20.5 MB | 33.3 MB |
| 5 | 4900478 | 7018858 | −30.18 % | 0.152 s | 0.180 s | 21.4 MB | 30.8 MB |
| 6 | 4665942 | 7018637 | −33.52 % | 0.171 s | 0.216 s | 23.9 MB | 32.6 MB |
| 7 | 4366767 | 6697019 | −34.80 % | 0.324 s | 0.703 s | 27.6 MB | 37.6 MB |
| 8 | 4353261 | 6683872 | −34.87 % | 0.347 s | 1.145 s | 27.6 MB | 45.4 MB |
| 9 | 4337620 | 6229179 | −30.37 % | 0.438 s | 2.835 s | 32.7 MB | 61.6 MB |
| 10 | 4130998 | 4912735 | −15.91 % | 4.897 s | 21.126 s | 33.7 MB | 170.9 MB |
| 11 | 3837890 | 3904964 | −1.72 % | 11.784 s | 30.668 s | 138.1 MB | 178.8 MB |

Without `bb.binast`, which is 12 of those 15 MB:

| Level | Size | Google | Difference | Time | Google | Memory | Google |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 816553 | 837942 | −2.55 % | 0.0064 s | 0.0066 s | 3.5 MB | 3.8 MB |
| 1 | 752444 | 771620 | −2.49 % | 0.0078 s | 0.0098 s | 3.9 MB | 4.1 MB |
| 2 | 735462 | 747277 | −1.58 % | 0.0118 s | 0.0150 s | 4.0 MB | 4.3 MB |
| 3 | 726748 | 742315 | −2.10 % | 0.0125 s | 0.0166 s | 4.0 MB | 4.1 MB |
| 4 | 705723 | 728080 | −3.07 % | 0.0158 s | 0.0249 s | 4.9 MB | 6.0 MB |
| 5 | 679766 | 702701 | −3.26 % | 0.0307 s | 0.0361 s | 5.7 MB | 6.9 MB |
| 6 | 677774 | 694816 | −2.45 % | 0.0314 s | 0.0439 s | 5.7 MB | 8.0 MB |
| 7 | 675815 | 688979 | −1.91 % | 0.0375 s | 0.0665 s | 5.7 MB | 13.8 MB |
| 8 | 674717 | 686100 | −1.66 % | 0.0397 s | 0.0932 s | 5.7 MB | 22.1 MB |
| 9 | 672634 | 683859 | −1.64 % | 0.0464 s | 0.144 s | 5.7 MB | 38.5 MB |
| 10 | 646197 | 649364 | −0.49 % | 0.599 s | 0.878 s | 9.7 MB | 13.8 MB |
| 11 | 637195 | 638949 | −0.27 % | 1.145 s | 2.393 s | 16.9 MB | 19.4 MB |

<!-- to here -->

Each encoder is a process of its own that reads a file, whose size it knows, and writes another one. They
take turns on the same core, which is reserved: no other program runs there. The time is that of the processor
for all the files: for each one, the least of three runs or more, without what an empty file takes. The memory is
the most that the process had for any of them. `mise run compare` measures all of it again, and
`mise run readme-tables` writes these tables. Reserving the core needs Linux and root, so `sudo` asks for the password.

There are a few exceptions, all of them with single files. With small ones, where starting is most of the work, the process
can take up to 0.3 MB more than Google's at levels 0 and 1, and up to 0.1 MB at level 3: they are the pages of the program
and of the C library, for the encoder itself takes less. Google's output is a little smaller for about one file of every
ten, and with a few hundred bytes or less its encoder can be faster at level 2. And at level 1, data that hardly gets shorter
can take up to 12 % more memory if it comes in small pieces.

At levels 0 and 1, the smaller the largest piece is, up to 16 KB, the less data the encoder keeps to copy from it. If there
is memory to spare, larger pieces make a smaller output.

## Develop

You need [mise](https://mise.jdx.dev) and git. mise installs everything else, at the
versions in `mise.toml`: Blood, Zig (whose `zig cc` is the C compiler that Blood needs)
and apm.

```sh
mise trust && mise install
mise run check       # types, lints and tests
mise run test        # only the tests
mise run lint        # only the lints
mise run conformance # Google's test suite and many cases more: docs/conformance.md
mise run compare     # size, time and memory per level against Google's encoder
mise run capi        # the library for C, in target/capi
mise run capi-test   # its tests, with programs in C
mise run google      # Google's brotli, to test against, in target/brotli-ref
mise run agents      # the Blood skill, for coding agents
```

Run Blood through `tools/blood`, not `blood`: it sets Zig as the C compiler. Blood keeps its cache in
`~/.cache/blood`, and everything else goes in `target/`.

Commits follow [Conventional Commits](https://www.conventionalcommits.org), and the next version comes
from them. `gh workflow run release.yml` releases it on GitHub Actions, which runs the tests, builds the library for C and,
if all of that passes, writes the version in `package.blood`, tags it and makes the release. Blood needs no more than the
tag to install it. The tests also run there on each pull request and on `main`.

## License

[MIT](LICENSE). The encoder follows part of the design of the Brotli Authors' encoder, some of
it through Dropbox's translation to Rust: [LICENSE.brotli](LICENSE.brotli) has their notices.
