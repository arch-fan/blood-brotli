# blood-brotli

A Brotli ([RFC 7932](https://www.rfc-editor.org/rfc/rfc7932)) encoder in pure
[Blood](https://github.com/anomalyco/blood): no FFI and no capabilities. Blood's own
`brotli` package only decompresses; this one, `brotli_encode`, is for the other half.

It has the 12 levels of Google's encoder, windows from 1 KiB to 16 MiB, streams with
`flush`, and dictionaries. It passes the encoder tests of Google's brotli v1.2.1
([docs/conformance.md](docs/conformance.md)), and on the files of those tests its output is
smaller than Google's at every level, in less time and with less memory.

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
let page = brotli_encode.compress_level(data, 5)?
let size = brotli_encode.compress_level_into(data, 5, mut out)?

// All the options. Values out of range fail with an EncodeError.
let big = brotli_encode.compress_with_options(data, brotli_encode.EncodeOptions { level: 9, window_log: 24 })?
```

A dictionary is any text that the decoder also has, such as the previous version of a file. The
decoder needs the same one: `brotli -d -D old.js`, for example.

```blood
let dict = brotli_encode.Dict.raw_content(old)
let patch = brotli_encode.compress_with_dict(new, dict)
```

`Encoder` takes the data in pieces and appends what is ready to `out`. After a `flush`, all the
data so far can be decompressed. The memory it takes depends on the level, the window and the
dictionary, not on how long the stream is. If you know about how long it will be, say so in
`size_hint`: short streams take less memory then.

```blood
let e = brotli_encode.Encoder.with_options(brotli_encode.EncodeOptions { level: 5 })?
let out: Vec<u8> = []
e.push("hello, ", mut out)?
e.flush(mut out)?
e.push("world", mut out)?
e.finish(mut out)?
```

`std.compress` has the same names and shapes for gzip and zstd.

## Levels

| Levels | How they work | Good for |
| --- | --- | --- |
| 0–3 | Take the last place with the same bytes, or the best of the last two at level 3, and use one code for each kind of symbol. From 2 on, they also try the next byte, and words of Brotli's own dictionary. | Data that is made and sent once |
| 4–9 | Look at more and more places, wait for better copies at the next bytes, and change the codes of the literals with the data and its context. | Pages made on request, and larger files at 7 to 9 |
| 10–11 | Look for the cheapest way to write each block, once or twice. | Files that are compressed once and sent many times |

Against Google's encoder (v1.2.1), with the 24 files of its tests that are not compressed,
14,805,172 bytes in all, and a window of 2^24:

| Level | Size | Google | Difference | Time | Google | Memory | Google |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 7175022 | 7215077 | −0.56 % | 0.026 s | 0.034 s | 4.1 MB | 4.3 MB |
| 1 | 6632413 | 7079390 | −6.31 % | 0.038 s | 0.046 s | 4.5 MB | 5.0 MB |
| 2 | 6547660 | 7805038 | −16.11 % | 0.055 s | 0.074 s | 16.5 MB | 21.7 MB |
| 3 | 6493097 | 7776915 | −16.51 % | 0.059 s | 0.080 s | 16.5 MB | 21.6 MB |
| 4 | 5252861 | 7651037 | −31.34 % | 0.100 s | 0.147 s | 19.6 MB | 33.3 MB |
| 5 | 4935710 | 7018858 | −29.68 % | 0.144 s | 0.181 s | 19.4 MB | 30.8 MB |
| 6 | 4682263 | 7018637 | −33.29 % | 0.170 s | 0.211 s | 21.1 MB | 32.6 MB |
| 7 | 4470394 | 6697019 | −33.25 % | 0.281 s | 0.724 s | 24.9 MB | 37.6 MB |
| 8 | 4383376 | 6683872 | −34.42 % | 0.423 s | 1.132 s | 27.1 MB | 45.3 MB |
| 9 | 4262396 | 6229179 | −31.57 % | 0.674 s | 2.939 s | 32.9 MB | 61.5 MB |
| 10 | 4152580 | 4912735 | −15.47 % | 5.075 s | 20.199 s | 37.4 MB | 170.7 MB |
| 11 | 3833268 | 3904964 | −1.84 % | 11.043 s | 27.004 s | 160.6 MB | 178.8 MB |

Each encoder runs as a process of its own that knows the size of the file. The time is that of the
processor for all the files, on one fast core of an Intel Core Ultra 5 125U, and the memory is the
most that the process had for any of them. `mise run compare` measures all of it again.

One of the files, `bb.binast`, is 12 of those 15 MB. Without it, the output is from 0.2 % (level 11)
to 3.5 % (level 5) smaller than Google's, and it still takes less time and memory at every level: at 0
and 1, about 8 % less time. The exceptions are inputs of a few KB or less, where starting is most of
the work: Google's encoder can be faster at levels 0, 1, 10 and 11, and takes up to 0.2 MB less memory.

## Develop

You need [mise](https://mise.jdx.dev) and git. mise installs everything else, at the
versions in `mise.toml`: Blood, Zig (whose `zig cc` is the C compiler that Blood needs)
and apm.

```sh
mise trust && mise install
mise run check       # types, lints and tests
mise run test        # only the tests
mise run conformance # Google's test suite and many cases more: docs/conformance.md
mise run compare     # size, time and memory per level against Google's encoder
mise run google      # Google's brotli, to test against, in target/brotli-ref
mise run agents      # the Blood skill, for coding agents
mise run bump --auto # a new version
```

Run Blood through `tools/blood`, not `blood`: it sets Zig as the C compiler and keeps
the caches in `target/`.

Commits follow [Conventional Commits](https://www.conventionalcommits.org), and the next version comes
from them. `mise run bump --auto` runs the tests of `main` on GitHub Actions and, if they pass, writes it
in `package.blood`, tags it, pushes both and writes the release on GitHub. Blood needs no more than the
tag to install it. Nothing else runs the tests there, not even a push.

## License

[MIT](LICENSE). The encoder follows part of the design of the Brotli Authors' encoder, some of
it through Dropbox's translation to Rust: [LICENSE.brotli](LICENSE.brotli) has their notices.
