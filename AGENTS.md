# Working on blood-brotli

`brotli_encode` is a Brotli (RFC 7932) encoder in pure Blood. The package is the root of
this repository.

## Commands

- `mise run check`: types, lints and tests. Run it before every commit.
- `mise run test`: only the tests.
- `mise run conformance`: Google's test suite and thousands of generated cases
  (`docs/conformance.md`). Run it after any change to the encoder.
- `mise run compare`: size, time and memory per level against Google's encoder. `mise run bump` measures it
  too, for the tables of the README (`tools/readme-tables`): do not edit them.
- `mise run agents`: installs the official Blood skill in `.claude/skills/blood`. Read it
  before you touch a `.blood` file.
- `mise run google`: Google's brotli v1.2.1. The sources go in `target/google-brotli` and
  the command line tool in `target/brotli-ref`.
- `mise run install-check`: installs the last commit from Git in an empty project, and compresses
  with it.
- `mise run bump --auto`: releases the next version, if its tests pass on GitHub Actions, which only
  runs them for this. Its tag publishes it, and Blood's lock files keep it for good, so run it only
  when you are asked for a release.

## Rules

- Use `tools/blood` instead of `blood`, always. It sets Zig as the C compiler and keeps
  the caches in `target/`.
- The library is pure Blood: no FFI, no C and no capabilities (`caps: []`).
- `pub` is only for `lib.blood`. In `encoder/`, everything is `priv` but for what Blood 0.0.22 does not let
  other files use then: methods, their types, and what another namespace needs. Those go without a mark.
- The official decoder, `brotli`, is a dependency of the tests only.
- Google's brotli is a tool for tests only. Do not copy its files here.
- Blood reads every folder here except those that start with a dot, `target/` included, and
  refuses symbolic links. If a tool downloads `.blood` files, exclude their folder from the
  batches in `package.blood`.
- Conventional commits. `feat` makes a minor version, and `fix` and `perf` a patch (`cog.toml`).
