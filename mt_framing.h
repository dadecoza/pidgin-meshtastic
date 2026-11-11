#ifndef MT_FRAMING_H
#define MT_FRAMING_H
#include <stddef.h>
#include <stdint.h>
#define MT_FRAME_CAPACITY 512
/* One parser per connection; zero initialization/reset discards incomplete frames. */
typedef struct {
    unsigned state;
    size_t length, used;
    uint8_t payload[MT_FRAME_CAPACITY];
} MtFrameParser;
typedef void (*MtFrameCallback)(void *context, const uint8_t *payload, size_t length);
void mt_frame_reset(MtFrameParser *parser);
void mt_frame_feed(MtFrameParser *parser, const uint8_t *data, size_t length,
                   MtFrameCallback callback, void *context);
#endif
