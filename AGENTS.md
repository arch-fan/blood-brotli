# Working on blood-brotli

`brotli_encode` is a Brotli (RFC 7932) encoder in pure Blood. The package is the root of
this repository.

## Commands

- `mise run check`: types, lints and tests. Run it before every commit.
- `mise run test`: only the tests.
- `mise run conformance`: Google's test suite and thousands of generated cases
  (`docs/conformance.md`). Run it after any change to the encoder.
- `mise run compare`: size, time and memory per level against Google's encoder. `mise run readme-tables` measures it
  too, and writes the tables of the README: do not edit them, and run it only when you are asked. Both reserve a core while
  they measure (`tools/reserve-core`), and `sudo` asks for the password: without it, `readme-tables` writes nothing.
  Do not compile anything else meanwhile: the heat slows down all the cores.
- `mise run capi`: the library for C, in `target/capi`. `mise run capi-test` builds it and tests it with programs in
  C. Run it after any change to `capi/`, to the encoder or to `tools/blood-cc`.
- `mise run agents`: installs the official Blood skill in `.claude/skills/blood`. Read it
  before you touch a `.blood` file.
- `mise run google`: Google's brotli v1.2.1. The sources go in `target/google-brotli` and
  the command line tool in `target/brotli-ref`.
- `mise run install-check`: installs the last commit from Git in an empty project, and compresses
  with it.
- `cog bump --auto`: tags the next version and pushes it. The tag publishes it, and Blood's lock files keep it for good,
  so run it only when you are asked for a release, with `main` up to date and its tests passing. GitHub Actions makes the
  release when it gets the tag, if the tests pass there too (`release.yml`), with the library for C, which it builds,
  tests and signs (`tools/capi-package`). It runs the tests for nothing else, but `gh workflow run tests.yml` starts them.

## Rules

- Use `tools/blood` instead of `blood`, always. It sets Zig as the C compiler. Blood's cache goes in
  `~/.cache/blood`, because Blood refuses one inside a checkout, and the rest in `target/`.
- The library is pure Blood: no FFI, no C and no capabilities (`caps: []`).
- `pub` is only for `lib.blood`. In `encoder/`, everything is `priv` but for what Blood 0.0.23 does not let
  other files use then: methods, their types, and what another namespace needs. Those go without a mark.
- FFI is only for `capi/`, a package apart that turns pointers and sizes into calls to `lib.blood`. Its functions
  do what those of Google's `brotli/encode.h` do: `capi/test.c` has to pass with Google's encoder too.
- The official decoder, `brotli`, is a dependency of the tests only.
- Google's brotli is a tool for tests only. Do not copy its files here.
- Blood reads every folder here except those that start with a dot, `target/` included, and
  refuses symbolic links. If a tool downloads `.blood` files, exclude their folder from the
  batches in `package.blood`.
- Conventional commits. `feat` makes a minor version, and `fix` and `perf` a patch (`cog.toml`).
