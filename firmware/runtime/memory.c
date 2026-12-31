#include <stddef.h>

void *memset(void *destination, int value, size_t count) {
    unsigned char *p=destination;
    while(count--) *p++=(unsigned char)value;
    return destination;
}
