#pragma once

#ifndef _WIN32
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define strcmpi Compat_strcmpi
#define _strcmpi Compat_strcmpi
#define stricmp Compat_strcmpi
#define strnicmp Compat_strnicmp
#define strlwr Compat_strlwr
#define _strlwr Compat_strlwr
#define strupr Compat_strupr
#define itoa Compat_itoa
#define _vsnprintf vsnprintf

inline int Compat_strcmpi(const char* p_a, const char* p_b)
{
	int a, b;
	do {
		a = tolower((unsigned char) *p_a++);
		b = tolower((unsigned char) *p_b++);
	} while (a && a == b);
	return a - b;
}

inline int Compat_strnicmp(const char* p_a, const char* p_b, size_t p_count)
{
	int a = 0, b = 0;
	while (p_count--) {
		a = tolower((unsigned char) *p_a++);
		b = tolower((unsigned char) *p_b++);
		if (!a || a != b) {
			break;
		}
	}
	return a - b;
}

inline char* Compat_strlwr(char* p_str)
{
	for (char* p = p_str; *p; p++) {
		*p = (char) tolower((unsigned char) *p);
	}
	return p_str;
}

inline char* Compat_strupr(char* p_str)
{
	for (char* p = p_str; *p; p++) {
		*p = (char) toupper((unsigned char) *p);
	}
	return p_str;
}

inline char* Compat_itoa(int p_value, char* p_str, int p_radix)
{
	char digits[sizeof(int) * 8];
	unsigned int value = (unsigned int) p_value;
	char* out = p_str;
	int count = 0;

	if (p_radix == 10 && p_value < 0) {
		*out++ = '-';
		value = 0u - value;
	}

	do {
		digits[count++] = "0123456789abcdefghijklmnopqrstuvwxyz"[value % p_radix];
		value /= p_radix;
	} while (value);

	while (count) {
		*out++ = digits[--count];
	}

	*out = '\0';
	return p_str;
}
#endif
