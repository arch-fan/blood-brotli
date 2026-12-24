/* Tests of the library for C, as a program that uses it. `mise run capi-test` builds it with the .a, with the .so and
   with Google's own encoder, which has to pass too: then what is tested here is what that one does. Google's decoder
   reads what comes out.

     test GROUP FILE   runs a group of tests, with the data of the file
     test library FILE.so   looks at the .so instead */

#include <dlfcn.h>
#include <elf.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <brotli/decode.h>
#include <brotli/encode.h>

#define CHECK(ok) \
  do { \
    if (!(ok)) { \
      fprintf(stderr, "capi/test.c:%d: %s\n", __LINE__, #ok); \
      exit(1); \
    } \
  } while (0)
#define LEN(array) (sizeof(array) / sizeof(*(array)))

typedef struct Bytes {
  uint8_t* at;
  size_t size;
} Bytes;

static Bytes room_for(size_t size) {
  Bytes b = {malloc(size + 1), size};
  CHECK(b.at);
  return b;
}

static Bytes read_file(const char* path) {
  FILE* f = fopen(path, "rb");
  CHECK(f);
  CHECK(!fseek(f, 0, SEEK_END));
  Bytes b = room_for((size_t)ftell(f));
  rewind(f);
  CHECK(fread(b.at, 1, b.size, f) == b.size);
  fclose(f);
  return b;
}

/* The same numbers each time, for each thread its own. */
static uint32_t next(uint64_t* seed) {
  *seed = *seed * 6364136223846793005u + 1442695040888963407u;
  return (uint32_t)(*seed >> 33);
}

/* Noise, runs and copies of what came before. */
static Bytes made_up(uint64_t* seed, size_t size) {
  Bytes b = room_for(size);
  for (size_t i = 0; i < size;) {
    size_t left = size - i, n = 1 + next(seed) % 200, kind = next(seed) % 4;
    if (n > left) n = left;
    if (kind == 0) {
      while (n--) b.at[i++] = (uint8_t)next(seed);
    } else if (kind == 1 || i == 0) {
      memset(b.at + i, 'a' + next(seed) % 4, n);
      i += n;
    } else {
      size_t back = 1 + next(seed) % i;
      while (n--) b.at[i] = b.at[i - back], i++;
    }
  }
  return b;
}

/* Metadata that the decoder found, without the empty blocks: a flush writes those too. */
typedef struct Seen {
  size_t blocks, size;
  uint8_t bytes[64];
} Seen;

static void on_start(void* seen, size_t size) {
  if (size > 0) ((Seen*)seen)->blocks++;
}

static void on_chunk(void* seen, const uint8_t* data, size_t size) {
  Seen* s = seen;
  for (size_t i = 0; i < size; i++, s->size++)
    if (s->size < sizeof(s->bytes)) s->bytes[s->size] = data[i];
}

/* Whether `stream` is `want` and nothing more. If it is not `whole`, it may go on. */
static int decodes(const uint8_t* stream, size_t size, const uint8_t* want, size_t want_size, int whole, Seen* seen) {
  BrotliDecoderState* d = BrotliDecoderCreateInstance(0, 0, 0);
  Bytes out = room_for(want_size + 1);
  uint8_t* next_out = out.at;
  size_t left = out.size;
  CHECK(d);
#ifdef GOOGLE
  /* Only Google's encoder writes windows of over 2^24. */
  BrotliDecoderSetParameter(d, BROTLI_DECODER_PARAM_LARGE_WINDOW, 1);
#endif
  if (seen) BrotliDecoderSetMetadataCallbacks(d, on_start, on_chunk, seen);
  BrotliDecoderResult r = BrotliDecoderDecompressStream(d, &size, &stream, &left, &next_out, 0);
  int ok = r == (whole ? BROTLI_DECODER_RESULT_SUCCESS : BROTLI_DECODER_RESULT_NEEDS_MORE_INPUT) && size == 0 &&
           out.size - left == want_size && !memcmp(out.at, want, want_size);
  BrotliDecoderDestroyInstance(d);
  free(out.at);
  return ok;
}

/* At once, checked. The caller frees it. */
static Bytes compress(Bytes in, int quality, int lgwin) {
  size_t most = BrotliEncoderMaxCompressedSize(in.size);
  Bytes out = room_for(most);
  CHECK(BrotliEncoderCompress(quality, lgwin, BROTLI_DEFAULT_MODE, in.size, in.at, &out.size, out.at));
  CHECK(out.size > 0 && out.size <= most);
  CHECK(decodes(out.at, out.size, in.at, in.size, 1, 0));
  return out;
}

static int same(Bytes a, Bytes b) { return a.size == b.size && !memcmp(a.at, b.at, a.size); }

static void test_sizes(void) {
  CHECK(BrotliEncoderVersion() == 0x1002001);
  CHECK(BrotliEncoderMaxCompressedSize(0) == 2);
  CHECK(BrotliEncoderMaxCompressedSize(1) == 7);
  CHECK(BrotliEncoderMaxCompressedSize(1 << 14) == (1 << 14) + 10);
  CHECK(BrotliEncoderMaxCompressedSize(SIZE_MAX) == 0);
  CHECK(BrotliEncoderMaxCompressedSize(SIZE_MAX / 2) == SIZE_MAX / 2 + (SIZE_MAX / 2 >> 14) * 4 + 6);
}

static void test_ranges(Bytes in) {
  static const int asked[][2] = {{-1, 22}, {INT32_MIN, 22}, {12, 22}, {INT32_MAX, 22}, {5, 9}, {5, -7}, {5, INT32_MIN}};
  static const int taken[][2] = {{0, 22}, {0, 22}, {11, 22}, {11, 22}, {5, 10}, {5, 10}, {5, 10}};
  for (size_t i = 0; i < LEN(asked); i++) {
    Bytes a = compress(in, asked[i][0], asked[i][1]), b = compress(in, taken[i][0], taken[i][1]);
    CHECK(same(a, b));
    free(a.at), free(b.at);
  }
  /* Google's encoder writes another kind of stream for these. */
  for (int lgwin = 25; lgwin < 40; lgwin += 5) {
    Bytes a = compress(in, 5, lgwin);
#ifndef GOOGLE
    Bytes b = compress(in, 5, 24);
    CHECK(same(a, b));
    free(b.at);
#endif
    free(a.at);
  }
  /* Any mode will do. */
  Bytes out = room_for(BrotliEncoderMaxCompressedSize(in.size));
  CHECK(BrotliEncoderCompress(5, 22, (BrotliEncoderMode)7, in.size, in.at, &out.size, out.at));
  CHECK(decodes(out.at, out.size, in.at, in.size, 1, 0));
  free(out.at);
}

static void test_room(Bytes in) {
  uint8_t byte = 0;
  size_t size = 1;
  CHECK(BrotliEncoderCompress(11, 22, BROTLI_MODE_TEXT, 0, 0, &size, &byte) && size == 1 && byte == 6);
  size = 0;
  CHECK(!BrotliEncoderCompress(11, 22, BROTLI_MODE_TEXT, 0, 0, &size, &byte) && size == 0);
  CHECK(!BrotliEncoderCompress(11, 22, BROTLI_MODE_TEXT, in.size, in.at, &size, 0) && size == 0);
  for (int quality = 0; quality <= 11; quality++) {
    Bytes all = compress(in, quality, 22), out = room_for(all.size);
    CHECK(BrotliEncoderCompress(quality, 22, BROTLI_MODE_GENERIC, in.size, in.at, &out.size, out.at) && same(all, out));
    out.size--;
    CHECK(!BrotliEncoderCompress(quality, 22, BROTLI_MODE_GENERIC, in.size, in.at, &out.size, out.at) && out.size == 0);
    free(all.at), free(out.at);
  }
}

/* What does not compress has to fit in what BrotliEncoderMaxCompressedSize says. */
static void test_noise(void) {
  static const size_t sizes[] = {1, 2, 5, 100, 16383, 16384, 16385, 65536, 65537, 131073, 300000, 1 << 20};
  uint64_t seed = 1;
  Bytes noise = room_for(sizes[LEN(sizes) - 1]);
  for (size_t i = 0; i < noise.size; i++) noise.at[i] = (uint8_t)next(&seed);
  for (size_t i = 0; i < LEN(sizes); i++) {
    Bytes in = {noise.at, sizes[i]};
    for (int quality = 0; quality <= 11; quality++) {
      free(compress(in, quality, 10).at);
      free(compress(in, quality, 24).at);
    }
  }
  free(noise.at);
}

/* How to compress a stream. */
typedef struct How {
  int quality, lgwin;
  /* The most input and output of each call, and 0 to take the output with BrotliEncoderTakeOutput. */
  size_t piece, room;
  /* Flushes after so many pieces, and writes a block of metadata after so many, if it is not 0. */
  size_t flush, metadata;
  uint32_t hint;
} How;

static BrotliEncoderState* new_stream(How how) {
  BrotliEncoderState* s = BrotliEncoderCreateInstance(0, 0, 0);
  CHECK(s);
  CHECK(BrotliEncoderSetParameter(s, BROTLI_PARAM_QUALITY, (uint32_t)how.quality));
  CHECK(BrotliEncoderSetParameter(s, BROTLI_PARAM_LGWIN, (uint32_t)how.lgwin));
  CHECK(BrotliEncoderSetParameter(s, BROTLI_PARAM_SIZE_HINT, how.hint));
  return s;
}

/* Does `op` with all of `in` until it is complete, and adds what comes out to `out`, whose room is `room`. */
static void run(BrotliEncoderState* s, BrotliEncoderOperation op, Bytes in, How how, Bytes* out, size_t room) {
  const uint8_t* next_in = in.at;
  size_t left = in.size;
  do {
    uint8_t* next_out = how.room ? out->at + out->size : 0;
    size_t given = room - out->size < how.room ? room - out->size : how.room, free_out = given, total = 0;
    CHECK(BrotliEncoderCompressStream(s, op, &left, &next_in, &free_out, &next_out, &total));
    CHECK(next_in == in.at + (in.size - left));
    if (how.room) {
      CHECK(next_out == out->at + out->size + (given - free_out));
      out->size += given - free_out;
      /* Some programs stop when there is room left, without looking if there is input left. */
      CHECK(free_out == 0 || (left == 0 && !BrotliEncoderHasMoreOutput(s)));
    } else {
      while (BrotliEncoderHasMoreOutput(s)) {
        size_t size = out->size % 3 * 1000;
        const uint8_t* more = BrotliEncoderTakeOutput(s, &size);
        CHECK(more && size > 0 && size <= room - out->size);
        memcpy(out->at + out->size, more, size);
        out->size += size;
      }
    }
  } while (left > 0 || BrotliEncoderHasMoreOutput(s));
}

static void test_stream(Bytes in, How how) {
  BrotliEncoderState* s = new_stream(how);
  size_t pieces = in.size / how.piece + 2;
  size_t room = BrotliEncoderMaxCompressedSize(in.size) + pieces * 16;
  Bytes out = room_for(room);
  Seen seen = {0};
  size_t blocks = 0, noted = 0;
  out.size = 0;
  for (size_t from = 0, count = 1; from < in.size; count++) {
    Bytes piece = {in.at + from, in.size - from < how.piece ? in.size - from : how.piece};
    from += piece.size;
    int flush = how.flush && count % how.flush == 0;
    if (from == in.size && how.flush == 0 && how.metadata == 0) {
      /* The last piece may come with the end. */
      run(s, BROTLI_OPERATION_FINISH, piece, how, &out, room);
      break;
    }
    run(s, flush ? BROTLI_OPERATION_FLUSH : BROTLI_OPERATION_PROCESS, piece, how, &out, room);
    if (flush && in.size < 5000) CHECK(decodes(out.at, out.size, in.at, from, 0, 0));
    if (how.metadata && count % how.metadata == 0) {
      uint8_t note[] = "note";
      /* When its output is taken without a copy, Google's encoder wants one call more to see that the block is over, and
         after an empty one that call would start another. */
      Bytes b = {note, how.room && blocks % 2 ? 0 : 4};
      run(s, BROTLI_OPERATION_EMIT_METADATA, b, how, &out, room);
      if (!how.room) run(s, BROTLI_OPERATION_EMIT_METADATA, (Bytes){note, 0}, how, &out, room);
      blocks++;
      noted += b.size;
    }
  }
  if (!BrotliEncoderIsFinished(s)) run(s, BROTLI_OPERATION_FINISH, (Bytes){0, 0}, how, &out, room);
  CHECK(BrotliEncoderIsFinished(s) && !BrotliEncoderHasMoreOutput(s));
  size_t none = 0;
  CHECK(!BrotliEncoderTakeOutput(s, &none) && none == 0);
  BrotliEncoderDestroyInstance(s);
  CHECK(decodes(out.at, out.size, in.at, in.size, 1, &seen));
  CHECK(seen.blocks == noted / 4 && seen.size == noted);
  CHECK(!noted || !memcmp(seen.bytes, "note", 4));
  free(out.at);
}

static void test_streams(uint64_t seed, int cases) {
  static const size_t sizes[] = {0, 1, 10, 300, 4000, 70000, 400000};
  static const size_t pieces[] = {1, 7, 1000, 65536, 1 << 20};
  static const size_t rooms[] = {0, 1, 100, 65536, 1 << 20};
  for (int i = 0; i < cases; i++) {
    size_t most = sizes[next(&seed) % LEN(sizes)];
    Bytes in = made_up(&seed, most ? next(&seed) % most : 0);
    How how = {.quality = (int)(next(&seed) % 12), .lgwin = 10 + (int)(next(&seed) % 15)};
    how.piece = pieces[next(&seed) % LEN(pieces)];
    if (in.size / how.piece > 5000) how.piece = 1000;
    how.room = rooms[next(&seed) % LEN(rooms)];
    if (next(&seed) % 3 == 0) how.flush = 1 + next(&seed) % 5;
    if (next(&seed) % 4 == 0) how.metadata = 1 + next(&seed) % 5;
    if (next(&seed) % 2) how.hint = next(&seed) % 2 ? (uint32_t)in.size : next(&seed) % 100000;
    test_stream(in, how);
    free(in.at);
  }
}

/* At once and in pieces, at each level. */
static void test_file(Bytes in) {
  for (int quality = 0; quality <= 11; quality++) {
    How how = {.quality = quality, .lgwin = 22, .piece = 50000, .room = 30000};
    free(compress(in, quality, 22).at);
    test_stream(in, how);
  }
}

static void* give_memory(void* opaque, size_t size) {
  (void)opaque;
  return malloc(size);
}
static void take_memory(void* opaque, void* at) {
  (void)opaque;
  free(at);
}

static void test_misuse(void) {
  static const uint32_t accepted[][2] = {
      {BROTLI_PARAM_MODE, 2}, {BROTLI_PARAM_QUALITY, 99}, {BROTLI_PARAM_QUALITY, (uint32_t)-1}, {BROTLI_PARAM_LGWIN, 99},
      {BROTLI_PARAM_LGWIN, 0}, {BROTLI_PARAM_LGBLOCK, 20}, {BROTLI_PARAM_DISABLE_LITERAL_CONTEXT_MODELING, 1},
      {BROTLI_PARAM_SIZE_HINT, UINT32_MAX}, {BROTLI_PARAM_SIZE_HINT, 0}, {BROTLI_PARAM_LARGE_WINDOW, 0},
      {BROTLI_PARAM_NPOSTFIX, 1}, {BROTLI_PARAM_NDIRECT, 12}, {BROTLI_PARAM_STREAM_OFFSET, 0}};
  static const uint32_t refused[][2] = {
      {BROTLI_PARAM_DISABLE_LITERAL_CONTEXT_MODELING, 2}, {BROTLI_PARAM_STREAM_OFFSET, (1u << 30) + 1}, {10, 0}, {UINT32_MAX, 0}};
  uint8_t in[10] = "123456789", out[100];
  const uint8_t* next_in = in;
  uint8_t* next_out = out;
  size_t left = sizeof(in), room = sizeof(out), total = 1;

  BrotliEncoderDestroyInstance(0);
  CHECK(!BrotliEncoderCreateInstance(give_memory, 0, 0));
#ifndef GOOGLE
  CHECK(!BrotliEncoderCreateInstance(give_memory, take_memory, 0));
#else
  BrotliEncoderDestroyInstance(BrotliEncoderCreateInstance(give_memory, take_memory, 0));
#endif

  BrotliEncoderState* s = BrotliEncoderCreateInstance(0, 0, 0);
  for (size_t i = 0; i < LEN(accepted); i++)
    CHECK(BrotliEncoderSetParameter(s, (BrotliEncoderParameter)accepted[i][0], accepted[i][1]));
  for (size_t i = 0; i < LEN(refused); i++)
    CHECK(!BrotliEncoderSetParameter(s, (BrotliEncoderParameter)refused[i][0], refused[i][1]));
#ifndef GOOGLE
  CHECK(!BrotliEncoderSetParameter(s, BROTLI_PARAM_STREAM_OFFSET, 1));
#endif
  CHECK(!BrotliEncoderIsFinished(s) && !BrotliEncoderHasMoreOutput(s));

  /* Without output, and without a total. */
  size_t nothing = 0;
  CHECK(BrotliEncoderCompressStream(s, BROTLI_OPERATION_PROCESS, &left, &next_in, &nothing, 0, 0));
  CHECK(left == 0 && next_in == in + sizeof(in));
  CHECK(!BrotliEncoderSetParameter(s, BROTLI_PARAM_QUALITY, 5));
  CHECK(BrotliEncoderCompressStream(s, BROTLI_OPERATION_FINISH, &left, &next_in, &room, &next_out, &total));
  CHECK(BrotliEncoderIsFinished(s) && total == sizeof(out) - room);
  CHECK(decodes(out, total, in, sizeof(in), 1, 0));

  /* Nothing can come after the end, but asking for it again is fine. */
  size_t before = room;
  CHECK(BrotliEncoderCompressStream(s, BROTLI_OPERATION_FINISH, &left, &next_in, &room, &next_out, &total));
  left = 1, next_in = in;
  CHECK(!BrotliEncoderCompressStream(s, BROTLI_OPERATION_PROCESS, &left, &next_in, &room, &next_out, &total));
  CHECK(left == 1 && next_in == in && room == before && total == sizeof(out) - room);
  BrotliEncoderDestroyInstance(s);

  /* More metadata than a block can have. */
  s = BrotliEncoderCreateInstance(0, 0, 0);
  left = (1 << 24) + 1;
  CHECK(!BrotliEncoderCompressStream(s, BROTLI_OPERATION_EMIT_METADATA, &left, &next_in, &room, &next_out, &total));
  BrotliEncoderDestroyInstance(s);
}

#ifndef GOOGLE
/* As many streams as there can be, twice. */
static void test_count(void) {
  enum { MOST = 65535 };
  static BrotliEncoderState* all[MOST];
  for (int i = 0; i < 2; i++) {
    for (int k = 0; k < MOST; k++) CHECK(all[k] = BrotliEncoderCreateInstance(0, 0, 0));
    CHECK(!BrotliEncoderCreateInstance(0, 0, 0));
    for (int k = 0; k < MOST; k++) BrotliEncoderDestroyInstance(all[k]);
  }
  /* One that is not there any more. */
  BrotliEncoderDestroyInstance(all[0]);
  CHECK(!BrotliEncoderSetParameter(all[0], BROTLI_PARAM_QUALITY, 5) && !BrotliEncoderHasMoreOutput(all[0]));
}
#endif

/* Threads: each one does its own, and then they take turns with the same streams. */
enum { THREADS = 8, SHARED = 40 };
static Bytes text;
static Bytes expected[12];
static BrotliEncoderState* shared[SHARED];
static pthread_mutex_t locks[SHARED];
static size_t given[SHARED];
static Bytes written[SHARED];

static void* work(void* arg) {
  uint64_t seed = 100 + (uint64_t)(uintptr_t)arg;
  test_streams(seed, 60);
  for (int i = 0; i < 24; i++) {
    Bytes out = compress(text, i % 12, 22);
    CHECK(same(out, expected[i % 12]));
    free(out.at);
  }
  for (int i = 0; i < 4000; i++) {
    size_t k = next(&seed) % SHARED;
    pthread_mutex_lock(&locks[k]);
    if (given[k] < text.size) {
      Bytes piece = {text.at + given[k], text.size - given[k] < 2000 ? text.size - given[k] : 2000};
      How how = {0};
      run(shared[k], BROTLI_OPERATION_PROCESS, piece, how, &written[k], 2 * text.size);
      given[k] += piece.size;
    }
    pthread_mutex_unlock(&locks[k]);
  }
  return 0;
}

static void test_threads(void) {
  pthread_t threads[THREADS];
  How how = {0};
  for (int i = 0; i < 12; i++) expected[i] = compress(text, i, 22);
  for (int i = 0; i < SHARED; i++) {
    how.quality = i % 12, how.lgwin = 10 + i % 15;
    shared[i] = new_stream(how);
    pthread_mutex_init(&locks[i], 0);
    written[i] = room_for(2 * text.size);
    written[i].size = 0;
  }
  for (size_t i = 0; i < THREADS; i++) CHECK(!pthread_create(&threads[i], 0, work, (void*)i));
  for (int i = 0; i < THREADS; i++) CHECK(!pthread_join(threads[i], 0));
  for (int i = 0; i < SHARED; i++) {
    run(shared[i], BROTLI_OPERATION_FINISH, (Bytes){text.at + given[i], text.size - given[i]}, how, &written[i], 2 * text.size);
    BrotliEncoderDestroyInstance(shared[i]);
    CHECK(decodes(written[i].at, written[i].size, text.at, text.size, 1, 0));
    free(written[i].at);
  }
  for (int i = 0; i < 12; i++) free(expected[i].at);
}

/* What the system says that the process has in memory, in KB. */
static long resident(void) {
  long pages = 0;
  FILE* f = fopen("/proc/self/statm", "r");
  CHECK(f && fscanf(f, "%*s %ld", &pages) == 1);
  fclose(f);
  return pages * 4;
}

static void* once(void* arg) {
  (void)arg;
  Bytes in = {text.at, 20000};
  How how = {.quality = 5, .lgwin = 18, .piece = 5000};
  free(compress(in, 5, 18).at);
  test_stream(in, how);
  return 0;
}

/* Threads that end and streams that are left halfway give all their memory back. */
static void test_leaks(void) {
  long before = 0;
  for (int i = 0; i < 1500; i++) {
    pthread_t t;
    if (i == 300) before = resident();
    CHECK(!pthread_create(&t, 0, once, 0) && !pthread_join(t, 0));
    How how = {.quality = i % 10, .lgwin = 18};
    BrotliEncoderState* s = new_stream(how);
    const uint8_t* next_in = text.at;
    size_t left = 50000, room = 0;
    CHECK(BrotliEncoderCompressStream(s, BROTLI_OPERATION_FLUSH, &left, &next_in, &room, 0, 0));
    BrotliEncoderDestroyInstance(s);
  }
  long after = resident();
  if (after > before + 4000) fprintf(stderr, "memory went from %ld to %ld KB\n", before, after);
  CHECK(after <= before + 4000);
}

/* The section of a type. */
static const Elf64_Shdr* section(Bytes elf, uint32_t type) {
  const Elf64_Ehdr* head = (const Elf64_Ehdr*)elf.at;
  const Elf64_Shdr* all = (const Elf64_Shdr*)(elf.at + head->e_shoff);
  for (int i = 0; i < head->e_shnum; i++)
    if (all[i].sh_type == type) return &all[i];
  CHECK(!"a section");
  return 0;
}

/* The .so exports the functions of encode.h and nothing else. */
static void test_exports(Bytes elf) {
  static const char* const names[] = {
      "BrotliEncoderCompress", "BrotliEncoderCompressStream", "BrotliEncoderCreateInstance", "BrotliEncoderDestroyInstance",
      "BrotliEncoderHasMoreOutput", "BrotliEncoderIsFinished", "BrotliEncoderMaxCompressedSize", "BrotliEncoderSetParameter",
      "BrotliEncoderTakeOutput", "BrotliEncoderVersion"};
  const Elf64_Shdr *symbols = section(elf, SHT_DYNSYM), *sections = (const Elf64_Shdr*)(elf.at + ((const Elf64_Ehdr*)elf.at)->e_shoff);
  const char* strings = (const char*)elf.at + sections[symbols->sh_link].sh_offset;
  size_t found = 0;
  for (size_t i = 0; i < symbols->sh_size / sizeof(Elf64_Sym); i++) {
    const Elf64_Sym* s = (const Elf64_Sym*)(elf.at + symbols->sh_offset) + i;
    if (s->st_shndx == SHN_UNDEF || ELF64_ST_BIND(s->st_info) == STB_LOCAL) continue;
    int known = 0;
    for (size_t k = 0; k < LEN(names); k++) known |= !strcmp(names[k], strings + s->st_name);
    if (!known) fprintf(stderr, "exports %s\n", strings + s->st_name);
    CHECK(known);
    found++;
  }
  CHECK(found == LEN(names));
}

/* It asks for a glibc of 2.28 at most. */
static void test_glibc(Bytes elf) {
  const Elf64_Shdr *needs = section(elf, SHT_GNU_verneed), *sections = (const Elf64_Shdr*)(elf.at + ((const Elf64_Ehdr*)elf.at)->e_shoff);
  const char* strings = (const char*)elf.at + sections[needs->sh_link].sh_offset;
  const uint8_t* at = elf.at + needs->sh_offset;
  int most = 0;
  for (uint32_t i = 0; i < needs->sh_info; i++) {
    const Elf64_Verneed* library = (const Elf64_Verneed*)at;
    const uint8_t* version_at = at + library->vn_aux;
    for (int k = 0; k < library->vn_cnt; k++) {
      const Elf64_Vernaux* version = (const Elf64_Vernaux*)version_at;
      int minor = 0;
      if (sscanf(strings + version->vna_name, "GLIBC_2.%d", &minor) != 1) fprintf(stderr, "needs %s\n", strings + version->vna_name);
      CHECK(minor > 0);
      if (minor > most) most = minor;
      version_at += version->vna_next;
    }
    at += library->vn_next;
  }
  printf("needs glibc 2.%d\n", most);
  CHECK(most > 0 && most <= 28);
}

typedef BROTLI_BOOL (*Compress)(int, int, BrotliEncoderMode, size_t, const uint8_t*, size_t*, uint8_t*);
static pthread_barrier_t turn;

static void* use(void* library) {
  Compress compress;
  *(void**)&compress = dlsym(library, "BrotliEncoderCompress");
  uint8_t out[100];
  size_t size = sizeof(out);
  CHECK(compress && compress(5, 22, BROTLI_MODE_GENERIC, 5, (const uint8_t*)"hello", &size, out));
  CHECK(decodes(out, size, (const uint8_t*)"hello", 5, 1, 0));
  pthread_barrier_wait(&turn);
  pthread_barrier_wait(&turn);
  return 0;
}

/* A thread may end after the library it used is closed. */
static void test_unload(const char* path) {
  for (int i = 0; i < 3; i++) {
    pthread_t t;
    void* library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    CHECK(library && !pthread_barrier_init(&turn, 0, 2) && !pthread_create(&t, 0, use, library));
    pthread_barrier_wait(&turn);
    CHECK(!dlclose(library));
    pthread_barrier_wait(&turn);
    CHECK(!pthread_join(t, 0) && !pthread_barrier_destroy(&turn));
  }
}

int main(int argc, char** argv) {
  CHECK(argc == 3);
  const char* group = argv[1];
  text = read_file(argv[2]);
  if (!strcmp(group, "basic")) {
    test_sizes();
    test_misuse();
#ifndef GOOGLE
    test_count();
#endif
    test_ranges(text);
    test_room(text);
  } else if (!strcmp(group, "file")) {
    test_file(text);
  } else if (!strcmp(group, "noise")) {
    test_noise();
  } else if (!strcmp(group, "streams")) {
    test_streams(text.size, 1000);
  } else if (!strcmp(group, "threads")) {
    test_threads();
  } else if (!strcmp(group, "leaks")) {
    test_leaks();
  } else if (!strcmp(group, "library")) {
    test_exports(text);
    test_glibc(text);
    test_unload(argv[2]);
  } else {
    CHECK(!"a group of tests");
  }
  free(text.at);
  return 0;
}
