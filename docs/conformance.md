# Conformance

`mise run conformance` compresses a few thousand inputs with `brotli_encode` and checks that
two decoders give each one back. It has Google's test suite for brotli v1.2.1, case by case, and
generated cases that look for the bugs an encoder tends to have.

```sh
mise run conformance               # everything
mise run conformance random edges  # the cases whose group or name has one of these texts
mise run conformance -j 2 -x cmake # two processes, and stop after the first failures
```

It prints how many cases pass in each group and exits with 1 if any fails. It downloads and
builds Google's brotli the first time (`mise run google`). Nothing of Google's is in this
repository: the suite reads its files from `target/google-brotli`.

`mise run check` does not run it. That one stays fast and needs no download: it has the tests of
the library and a few hundred random cases, with the first of the two decoders.

## How it works

The suite is a package apart, in `conformance/`, because it reads files and starts processes.
`brotli_encode` keeps `caps: []`. A project that installs it downloads these files with the rest of
the repository, but does not compile them or get the dependencies of the tests.

It is a program and not `test` blocks, to run in parallel and with a release build. It starts
itself again to run the cases in other processes, six at most. If a case traps, does not end or
needs more than 1 GiB of memory, only that case fails. The largest one takes 0.6 GiB.

### The two decoders

Every stream goes through both of these, and the output must be the input:

- Blood's official `brotli` package.
- Google's command line tool, `target/brotli-ref`, as a process.

The official package has no dictionaries, so **streams with a dictionary only go through
Google's** (`brotli-ref -D`). That tool takes dictionaries of 50,331,660 bytes at most: larger
ones have not been checked.

There are three more checks for each stream:

- After each `flush`, what there is of the stream plus the byte `0x03` (an empty last meta-block)
  is a complete stream of the input so far.
- The window that the header declares is not larger than the one asked for. Decoders would read
  the stream, but with more memory than they were promised.
- The size limit, where Google's test has one.

### Our own cases

| Group | What it has |
| --- | --- |
| `random` | Random data, dictionaries, levels, windows, size hints, `push` sizes and flushes from fixed seeds. The data is a mix of words, noise, runs, tables, pieces of the dictionary and copies from around the edge of the window. Half of the windows are of 10 to 12 bits, to overflow them many times. |
| `edges` | At every level: the first and last length of each insert and copy code, copies from the last distances in the window and the first ones out of it, sizes around the limits of the header's fields and of blocks, words of the static dictionary in noise, copies that go on past the end of a dictionary, and the farthest distance there is a code for. |
| `long-streams` | At every level: streams much longer than the window, at once and in pieces. In pieces they must take about the same size. |
| `memory` | At every level: the memory in use does not grow with the input, once the stream is longer than two windows and a block. glibc is told to return what is freed to the system, because otherwise it keeps some, and how much depends on its version. |

## Google's tests

This is every test file in Google's repository. The cases have the same data, parameters and size
limits.

### Ported

| File | Group |
| --- | --- |
| `CMakeLists.txt` with `tests/run-roundtrip-test.cmake` | `cmake`: seven files at levels 1, 6, 9 and 11, with the window that the command line tool chooses. |
| `CMakeLists.txt` with `tests/run-compatibility-test.cmake` | `decoder-testdata`: every `tests/testdata/*.compressed*`, for the official package and for Google's tool. |
| `python/tests/compress_test.py` | `python-compress`: every file, level and window. |
| `python/tests/compressor_test.py` | `python-compressor`: every file and level, at once, in pieces, and in pieces with a flush after each. |
| `python/tests/_test_utils.py` | The list of files of the two above. |
| `go/cbrotli/cbrotli_test.go` | `go`: every test, but for the write after the end in `TestEncoderNoWrite`, which does not compile here. `TestDecodeFuzz` and `TestDecodeTrailingData` test the official package with streams of this encoder. |
| `java/org/brotli/wrapper/enc/BrotliEncoderChannelTest.java` | `java-channel`: every file of `test_corpus.zip`, at once and in chunks. |
| `java/org/brotli/wrapper/enc/BrotliOutputStreamTest.java` | `java-stream`: the same, and byte by byte. |
| `java/org/brotli/wrapper/enc/EncoderTest.java` | `java-encoder`: every file, with windows of 10 to 22 bits. |
| `java/org/brotli/wrapper/enc/UseCompoundDictionaryTest.java` | `java-dictionary`: every file with itself as the dictionary, and Google's size limit. |
| `java/org/brotli/wrapper/enc/EmptyInputTest.java` | `java-corner`: nothing takes one byte. |
| `java/org/brotli/wrapper/dec/CornerCasesTest.java` | `java-corner`: its two tests are round trips. |
| `java/org/brotli/dec/SynthTest.java` | `decoder-synth`: every stream, for both decoders. The suite reads them from the Java file. |
| `java/org/brotli/integration/BundleChecker.java`, `BundleHelper.java` and `BUILD.bazel` | `decoder-bundle`: `test_data.zip` with its checksums, and `fuzz_data.zip`, which only must not crash the decoder. |

Two things that Google's own tests don't do:

- `SynthTest.testSimplePrefixPlusExtraData` starts with `assumeTrue(false)`, so JUnit skips it. The
  suite counts it as skipped.
- In chunks, the two Java tests return without compressing if the file fits in one chunk. Those
  files have no `WRITE_CHUNKS` case here.

### Out

| File | Why |
| --- | --- |
| `python/tests/bro_test.py` | The options, files and pipes of a command line tool in Python. Its data, levels and windows are those of `compress_test.py`. |
| `python/tests/decompress_test.py`, `decompressor_test.py` | The Python functions that decompress: garbage at the end, limits that change, calls after the end. Their files are in `decoder-testdata`. |
| `tests/cli_test.sh` | The options of Google's command line tool. |
| `go/cbrotli/synth_test.go`, `go/brotli/synth_test.go`, `js/decode_synth_test.ts` and `.js`, `csharp/org/brotli/dec/SynthTest.cs` | The same streams as `SynthTest.java`, from the same generator. |
| `go/brotli/brotli_test.go` | The decoder in Go. Its round trips use Google's encoder, and are the ones of `cbrotli_test.go`. |
| `java/org/brotli/dec/DecodeTest.java`, `csharp/org/brotli/dec/DecodeTest.cs` | How the decoder's `InputStream` reads, at once and byte by byte. Its short texts are in `tests/testdata` too. |
| `java/org/brotli/dec/BitReaderTest.java`, `DictionaryTest.java`, `TransformTest.java`, `TestUtils.java`, and the same in `csharp` | The insides of the decoder: its bit reader, its copy of the static dictionary and its transforms. |
| `java/org/brotli/dec/CompoundDictionaryTest.java`, `SetDictionaryTest.java` | Decompressing with a dictionary, which the official package does not do. |
| `java/org/brotli/dec/EagerStreamTest.java`, `java/org/brotli/wrapper/dec/EagerStreamTest.java` | When the decoder's `InputStream` gives what it has. |
| `java/org/brotli/wrapper/dec/BrotliDecoderChannelTest.java`, `BrotliInputStreamTest.java`, `DecoderTest.java` | The Java classes that decompress. Their data is `test_data.zip`, which is in `decoder-bundle`. |
| `java/org/brotli/wrapper/common/SetRfcDictionaryTest.java`, `SetZeroDictionaryTest.java` | Changing the static dictionary of Google's library. |
| `java/org/brotli/wrapper/android/UseJniTest.java`, `java/org/brotli/integration/BrotliJniTestBase.java` | Loading a native library from Java. |
| `java/org/brotli/integration/Benchmark.java` | A benchmark. |
| `js/decode_test.ts` and `.js` | The decoder in JavaScript, with a block of metadata, which a stream of `SynthTest.java` has too, and with a dictionary, which the official package does not have. |
| `js/bundle_test.ts` and `.js`, `js/test_data.*` | The data of `test_data.zip` again. |
| `c/fuzz/decode_fuzzer.c`, `run_decode_fuzzer.c`, `test_fuzzer.sh` | A fuzzer of Google's decoder. The data that `test_fuzzer.sh` gives it is `fuzz_data.zip`, which is in `decoder-bundle`. |

`research/` and `scripts/` have no tests.

## Does it find bugs?

Each row is an error put in the encoder on purpose, and undone after running the suite. All of
them make it fail. The numbers are how many cases fail, without `java-channel` and `java-stream`,
which did not run. `memory` only ran for the one that keeps the data. The last column says whether
`mise run check` finds the error too.

| Error | Cases that fail | `check` |
| --- | --- | --- |
| `INSERT_EXTRA`: 11 extra bits and not 12 for inserts of 2114 bytes and more | `python` 24, `random` 271, `edges` 61, `long-streams` 6 | yes |
| Copies reach one byte farther than the window lets them | `python` 7, `java-encoder` 30, `random` 442, `edges` 67, `long-streams` 74 | yes |
| Distances to the dictionary are one too long, levels 10 and 11 | `random` 76, `edges` 1 | **no** |
| The same, levels 0 to 9 | `go` 1, `java-dictionary` 16, `random` 388, `edges` 3 | **no** |
| `flush` leaves the last bits for later | `python` 22, `random` 1504 | yes |
| The context map does not say that it is move-to-front | every group but `java-dictionary` and `java-corner` | yes |
| The context of signed literals is wrong | `python` 44, `java-encoder` 13, `java-corner` 1, `random` 222, `edges` 24, `long-streams` 16 | yes |
| The recent distances change with a meta-block that ends up stored | `python` 2, `random` 28 | yes |
| The last distance, used again, goes twice in the recent ones | `cmake` 7, `python` 38, `java-encoder` 39, `random` 298, `edges` 169, `long-streams` 52 | yes |
| The block type before the current one is not updated | `cmake` 8, `python` 22, `java-encoder` 26, `random` 109, `edges` 74, `long-streams` 20 | yes |
| The extra bits of distances ignore the postfix | every group but `cmake` | yes |
| Words of the static dictionary are one off, levels 2 to 9 | every group with text | yes |
| 65,537 bytes take a header for 65,536 | `edges` 24 | **no** |
| The shape of a prefix code with four symbols is wrong | every group but `java-dictionary` | yes |
| The header declares the next window. Decoders read the stream | every group | yes |
| A stream keeps all of its data | `memory` 17 | yes |
| The index of positions does not move with the data | `random` 12, `long-streams` 36 | yes |
| Words of the static dictionary in noise are written as copies, level 10. Version 0.1.0 had this one, and `words in noise` is from then | `edges` 1 | yes |
| Two copies become one where a chunk of 32 KiB ends, and it goes on past the end of the dictionary, levels 10 and 11. In 0.1.0 too | `edges` 4 | **no** |
| Copies from out of the window go to the recent distances, level 10. In 0.1.0 too | `edges` 1 | **no** |

`check` cannot see errors with a dictionary, because the official package does not read those
streams. Run the suite after any change to the encoder.

Inputs over 1 GiB are compressed as a stream (`WHOLE` in `encoder/encode.blood`), and no case is
that long. One of 1,124,460,146 bytes was tried by hand, at once at levels 1 and 5 and in
pieces at 0 and 9, and Google's tool gave it back whole.
