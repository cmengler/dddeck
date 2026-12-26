// Bambuddy's words, colours and weights, turned into what the panel can show.
#pragma once
#include <cstddef>
#include <cstdint>

// Copies UTF-8 text as plain ASCII, which is all the panel's fonts can draw: accented Latin
// letters lose their accents (e -> e, ss for the sharp s), anything else becomes '?'.
// Never cuts a character in half.
void copy_ascii(char *dst, size_t size, const char *src);
// The same for a file name, without its .gcode.3mf, .3mf or .gcode.
void copy_name(char *dst, size_t size, const char *src);
// A colour as Bambuddy sends it, "RRGGBBAA" or "RRGGBB" with or without #. 0 when unreadable.
uint32_t parse_rgb(const char *hex);
int bounded_grams(float grams);
