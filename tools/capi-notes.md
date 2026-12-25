#### Library for C
`libblood_brotli-*-linux-x86_64.tar.gz` has the `.a`, the `.so` and `brotli/encode.h`, with the functions of Google's
`libbrotlienc`. It needs a processor with AVX2 and, for the `.so`, glibc 2.28 or later. How to use it, and what is not
as in Google's: [Use from C](https://github.com/arch-fan/blood-brotli#use-from-c). GitHub Actions
built it, and `gh attestation verify libblood_brotli-*-linux-x86_64.tar.gz --repo arch-fan/blood-brotli` checks it.
