/* The lettering of Modern's conversations: drawn by hand as pen strokes after the original's shapes, sharp at any size. */
#ifndef LETTERS_H
#define LETTERS_H
#include <stdint.h>

#define LETTER_SIZE 0.74f       /* one unit of the drawings, in the plate's pixels */
enum { LETTER_LEFT = 2, LETTER_COLS = 15, LETTER_ROWS = 15 }; /* room round a letter, in units */
typedef struct { uint8_t ink, edge; } Ink;

float letter_wide(int c);       /* how far to the next letter, in units */
Ink *letter_draw(int c, float k, int *w, int *h); /* k: pixels to a unit. Caller frees. */
#endif
