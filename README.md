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
let page = brotli_encode.compress_level(data, 5)
let size = brotli_encode.compress_level_into(data, 5, mut out)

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
`size_hint`: short streams take less memory then.

```blood
let e = brotli_encode.Encoder.with_options(brotli_encode.EncodeOptions { level: 5 })
let out: Vec<u8> = []
e.push("hello, ", mut out)
e.flush(mut out)
e.push("world", mut out)
e.finish(mut out)
```

With a dictionary, `Encoder.with_dict(opts, dict)` keeps it. To use the same one for more streams, give
each one a `dict.clone()`, which takes much less than making it again.

The names and shapes are those of `std.compress.gzip` and `std.compress.zstd`. Those two take levels and
windows out of range as the nearest one, instead of refusing them.

All the API is in [`lib.blood`](lib.blood). What is in `encoder/` is not part of it, and may change in any
version.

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

Version 0.2.0 against Google's 1.2.1, on one core of an Intel Core Ultra 5 125U, on 2026-12-24:

| Level | Size | Google | Difference | Time | Google | Memory | Google |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 7175013 | 7215077 | −0.56 % | 0.026 s | 0.034 s | 4.1 MB | 4.3 MB |
| 1 | 6631620 | 7079390 | −6.32 % | 0.038 s | 0.046 s | 4.6 MB | 5.1 MB |
| 2 | 6546877 | 7805038 | −16.12 % | 0.055 s | 0.074 s | 16.5 MB | 21.7 MB |
| 3 | 6492430 | 7776915 | −16.52 % | 0.059 s | 0.080 s | 16.5 MB | 21.6 MB |
| 4 | 5252741 | 7651037 | −31.35 % | 0.099 s | 0.146 s | 19.5 MB | 33.3 MB |
| 5 | 4934282 | 7018858 | −29.70 % | 0.139 s | 0.178 s | 19.5 MB | 30.8 MB |
| 6 | 4681289 | 7018637 | −33.30 % | 0.165 s | 0.214 s | 21.2 MB | 32.6 MB |
| 7 | 4470589 | 6697019 | −33.25 % | 0.270 s | 0.729 s | 25.0 MB | 37.6 MB |
| 8 | 4382397 | 6683872 | −34.43 % | 0.404 s | 1.161 s | 27.1 MB | 45.3 MB |
| 9 | 4262691 | 6229179 | −31.57 % | 0.635 s | 2.877 s | 32.8 MB | 61.5 MB |
| 10 | 4134055 | 4912735 | −15.85 % | 5.044 s | 20.489 s | 36.5 MB | 170.8 MB |
| 11 | 3813954 | 3904964 | −2.33 % | 11.322 s | 29.140 s | 157.7 MB | 178.7 MB |

<!-- to here -->

Each encoder is a process of its own that reads a file, whose size it knows, and writes another one. They
take turns on the same core. The time is that of the processor for all the files: for each one, the least
of three runs or more, without what an empty file takes. The memory is the most that the process had for any of
them. `mise run compare` measures all of it again, and each release does it for these tables.

Small inputs, where starting is most of the work, are the exception: Google's encoder can be faster with a few
KB or less at levels 0 and 1, and with up to about 16 KB at level 10, and takes up to 0.2 MB less memory at
levels 0 and 1.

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
