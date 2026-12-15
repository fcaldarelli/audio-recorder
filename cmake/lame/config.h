/* config.h portabile per compilare libmp3lame senza autotools (Windows/MSVC, macOS, Linux). */
#ifndef LAME_CONFIG_H
#define LAME_CONFIG_H

#define STDC_HEADERS 1
#define HAVE_STRCHR 1
#define HAVE_MEMCPY 1
#define HAVE_ERRNO_H 1
#define HAVE_FCNTL_H 1
#define HAVE_LIMITS_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1

#define PACKAGE "lame"
#define VERSION "3.100"

/* Ottimizzazioni generiche valide su tutte le piattaforme little-endian IEEE-754. */
#define USE_FAST_LOG 1
#define TAKEHIRO_IEEE754_HACK 1

#include <stdint.h>
#include <inttypes.h>

typedef float  ieee754_float32_t;
typedef double ieee754_float64_t;

#define HAVE_IEEE754_FLOAT32_T 1
#define HAVE_IEEE754_FLOAT64_T 1

#endif /* LAME_CONFIG_H */
