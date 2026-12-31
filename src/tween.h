/* Halfway pictures for walking creatures, worked out from the player's own art. Modern only. */
#ifndef TWEEN_H
#define TWEEN_H
#include "archive.h"
/* From a creature's sheet (4 standing pictures, then 4 or 8 striding), makes 4 or 8: between standing
 * and the first stride in each direction, then the second. 0 on success. */
int tween_make(const Image *from, const uint8_t palette[768], Image *out);
#endif
