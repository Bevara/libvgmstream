/*
 *  Symbols vgmstream references that mm_solver_minimal_1.0.1 does not export
 *  (atol is not even in the full solver). A side module whose imports are not
 *  all resolved never instantiates - the filter simply never registers - so
 *  each is defined here, as libape, libjxr, libxcf and libsndfile already do.
 *
 *  On the decoding path, so real implementations:
 *    - cosf       ADX header: the decoder's prediction coefficients (meta/adx.c)
 *    - expf       KA1A decoder (coding/libs/ka1a_dec.c); also fades
 *    - sinf       ISB header (meta/isb.c); also fades
 *    - strtoull   ADX / CRI key derivation (util/cri_keys.c, meta/adx.c)
 *    - toupper    case-insensitive name matching (util/string_utils.c)
 *    - atol       NWA header (meta/nwa.c)
 *    - strtok     EA MPF/MUS name lists
 *  The float functions go through the double ones the solver exports, then
 *  round: the same results as a correctly rounded single-precision libm.
 *
 *  rand/srand only serve TXTP's random subsong selection, which the filter
 *  never reaches (txtp is not among its extensions). They use the classic LCG.
 */

#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <limits.h>

float cosf(float x) { return (float)cos((double)x); }
float sinf(float x) { return (float)sin((double)x); }
float expf(float x) { return (float)exp((double)x); }

static unsigned long vgm_rand_state = 1;

void srand(unsigned int seed) { vgm_rand_state = seed; }

int rand(void)
{
	vgm_rand_state = vgm_rand_state * 1103515245UL + 12345UL;
	return (int)((vgm_rand_state >> 16) & 0x7fff);
}

int toupper(int c)
{
	return (c >= 'a' && c <= 'z') ? c - ('a' - 'A') : c;
}

long atol(const char *s)
{
	return strtol(s, NULL, 10);
}

static int vgm_digit(int c, int base)
{
	int v;
	if (c >= '0' && c <= '9') v = c - '0';
	else if (c >= 'a' && c <= 'z') v = c - 'a' + 10;
	else if (c >= 'A' && c <= 'Z') v = c - 'A' + 10;
	else return -1;
	return v < base ? v : -1;
}

unsigned long long strtoull(const char *nptr, char **endptr, int base)
{
	const char *s = nptr;
	unsigned long long acc = 0;
	int neg = 0, any = 0, d;

	while (*s == ' ' || (*s >= '\t' && *s <= '\r')) s++;
	if (*s == '-') { neg = 1; s++; }
	else if (*s == '+') s++;

	if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')
	    && vgm_digit(s[2], 16) >= 0) {
		s += 2;
		base = 16;
	} else if (base == 0) {
		base = (s[0] == '0') ? 8 : 10;
	}

	for (; (d = vgm_digit(*s, base)) >= 0; s++) {
		if (any >= 0) {
			if (acc > (ULLONG_MAX - (unsigned)d) / (unsigned)base) any = -1;
			else { acc = acc * base + d; any = 1; }
		}
	}
	if (any < 0) acc = ULLONG_MAX;
	else if (neg) acc = -acc;
	if (endptr) *endptr = (char *)(any ? s : nptr);
	return acc;
}

char *strtok(char *str, const char *delim)
{
	static char *next;
	char *tok;

	if (str == NULL) str = next;
	if (str == NULL) return NULL;
	while (*str && strchr(delim, *str)) str++;   /* strspn: not in the minimal solver */
	if (*str == '\0') { next = NULL; return NULL; }
	tok = str;
	str += strcspn(str, delim);
	if (*str) { *str = '\0'; next = str + 1; }
	else next = NULL;
	return tok;
}
