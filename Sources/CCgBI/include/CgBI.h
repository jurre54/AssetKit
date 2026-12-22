#ifndef ASSETKIT_CGBI_H
#define ASSETKIT_CGBI_H
#include <stddef.h>
#include <stdint.h>
/* Returns 1 for a decoded CgBI PNG, 0 for invalid/unsupported input. */
int cgbi_decode(const uint8_t *input, size_t length, uint8_t **rgba,
                uint32_t *width, uint32_t *height);
void cgbi_free(void *memory);
#endif
