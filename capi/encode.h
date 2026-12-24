/* The part of Google's brotli/encode.h, version 1.2.1, that blood-brotli has: the same names, types and values,
   so that programs written for that one compile with this one. Either header works with either library.
   https://github.com/arch-fan/blood-brotli */

#ifndef BROTLI_ENC_ENCODE_H_
#define BROTLI_ENC_ENCODE_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* These are in brotli/types.h too, which Google's decoder includes. */
#ifndef BROTLI_BOOL
#define BROTLI_BOOL int
#endif
#ifndef BROTLI_TRUE
#define BROTLI_TRUE 1
#endif
#ifndef BROTLI_FALSE
#define BROTLI_FALSE 0
#endif
#ifndef BROTLI_COMMON_TYPES_H_
typedef void* (*brotli_alloc_func)(void* opaque, size_t size);
typedef void (*brotli_free_func)(void* opaque, void* address);
#endif

/* Numbers out of these ranges are taken as the nearest one. */
#define BROTLI_MIN_QUALITY 0
#define BROTLI_MAX_QUALITY 11
#define BROTLI_MIN_WINDOW_BITS 10
#define BROTLI_MAX_WINDOW_BITS 24
/* Taken as 24: windows over that are not in RFC 7932. */
#define BROTLI_LARGE_MAX_WINDOW_BITS 30
#define BROTLI_MIN_INPUT_BLOCK_BITS 16
#define BROTLI_MAX_INPUT_BLOCK_BITS 24

typedef enum BrotliEncoderMode {
  BROTLI_MODE_GENERIC = 0,
  BROTLI_MODE_TEXT = 1,
  BROTLI_MODE_FONT = 2
} BrotliEncoderMode;

#define BROTLI_DEFAULT_QUALITY 11
#define BROTLI_DEFAULT_WINDOW 22
#define BROTLI_DEFAULT_MODE BROTLI_MODE_GENERIC

typedef enum BrotliEncoderOperation {
  /* Takes input. What it compresses to may come out later. */
  BROTLI_OPERATION_PROCESS = 0,
  /* Makes everything given so far readable. Call again until there is no more output. */
  BROTLI_OPERATION_FLUSH = 1,
  /* Ends the stream. Call again until BrotliEncoderIsFinished. */
  BROTLI_OPERATION_FINISH = 2,
  /* Writes the input, 16 MiB at most, as a block of metadata, which decoders skip. */
  BROTLI_OPERATION_EMIT_METADATA = 3
} BrotliEncoderOperation;

typedef enum BrotliEncoderParameter {
  /* Accepted, and changes nothing. */
  BROTLI_PARAM_MODE = 0,
  BROTLI_PARAM_QUALITY = 1,
  /* log2 of the window. */
  BROTLI_PARAM_LGWIN = 2,
  /* Accepted, and changes nothing. */
  BROTLI_PARAM_LGBLOCK = 3,
  /* Accepted if it is 0 or 1, and changes nothing. */
  BROTLI_PARAM_DISABLE_LITERAL_CONTEXT_MODELING = 4,
  /* About how many bytes there will be, or 0 if nobody knows: with few, it takes less memory. */
  BROTLI_PARAM_SIZE_HINT = 5,
  /* Accepted, and changes nothing: the window is of 2^24 at most. */
  BROTLI_PARAM_LARGE_WINDOW = 6,
  /* Accepted, and they change nothing. */
  BROTLI_PARAM_NPOSTFIX = 7,
  BROTLI_PARAM_NDIRECT = 8,
  /* Refused, unless it is 0: this always starts a stream of its own. */
  BROTLI_PARAM_STREAM_OFFSET = 9
} BrotliEncoderParameter;

/* A stream. Any thread can use it, but only one at a time. There can be 65,535 at once. */
typedef struct BrotliEncoderStateStruct BrotliEncoderState;

/* The version of Google's library that this follows: 1.2.1, as 0x1002001. */
uint32_t BrotliEncoderVersion(void);

/* The most that `input_size` bytes compress to, without flushes or metadata. 0 if it does not fit in a size_t. */
size_t BrotliEncoderMaxCompressedSize(size_t input_size);

/* Compresses `input_buffer` into `encoded_buffer`, which can't overlap it and has room for `*encoded_size` bytes, and
   puts in `*encoded_size` how many it wrote. Returns BROTLI_FALSE, and 0 there, if they don't fit: with room for
   BrotliEncoderMaxCompressedSize(input_size), they do. `mode` changes nothing. */
BROTLI_BOOL BrotliEncoderCompress(int quality, int lgwin, BrotliEncoderMode mode, size_t input_size,
                                  const uint8_t* input_buffer, size_t* encoded_size, uint8_t* encoded_buffer);

/* Returns NULL if it can't, and also if it is given functions to get memory with: this library only uses malloc.
   Pass 0, 0, 0. */
BrotliEncoderState* BrotliEncoderCreateInstance(brotli_alloc_func alloc_func, brotli_free_func free_func, void* opaque);

/* Frees a stream, ended or not. NULL is fine. */
void BrotliEncoderDestroyInstance(BrotliEncoderState* state);

/* Changes a parameter. Returns BROTLI_FALSE if it can't, and always after the first BrotliEncoderCompressStream. */
BROTLI_BOOL BrotliEncoderSetParameter(BrotliEncoderState* state, BrotliEncoderParameter param, uint32_t value);

/* Does `op` with `*available_in` bytes from `*next_in`, writes up to `*available_out` bytes to `*next_out`, and moves
   the four past what it took and wrote. The input and the output can't overlap. `total_out`, if it is not NULL, gets how
   many bytes came out in all.

   Call it again with the same `op` while there is input left or BrotliEncoderHasMoreOutput. It takes no input while
   there is output to take, and all of it otherwise: what that compresses to stays in memory until it is taken. Returns
   BROTLI_FALSE if there is input after the end, or too much metadata. */
BROTLI_BOOL BrotliEncoderCompressStream(BrotliEncoderState* state, BrotliEncoderOperation op, size_t* available_in,
                                        const uint8_t** next_in, size_t* available_out, uint8_t** next_out,
                                        size_t* total_out);

/* Whether the stream ended and all of it was taken. */
BROTLI_BOOL BrotliEncoderIsFinished(BrotliEncoderState* state);

/* Whether there is output to take. */
BROTLI_BOOL BrotliEncoderHasMoreOutput(BrotliEncoderState* state);

/* Takes output without a copy: up to `*size` bytes, or all there is if that is 0. Puts in `*size` how many, and returns
   where they are until the next call with this stream, or NULL if there are none. */
const uint8_t* BrotliEncoderTakeOutput(BrotliEncoderState* state, size_t* size);

#ifdef __cplusplus
}
#endif

#endif
