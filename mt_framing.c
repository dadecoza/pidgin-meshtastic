#include "mt_framing.h"
#include <string.h>
void mt_frame_reset(MtFrameParser *parser)
{
    memset(parser, 0, sizeof(*parser));
}
void mt_frame_feed(MtFrameParser *p, const uint8_t *data, size_t length,
                   MtFrameCallback callback, void *context)
{
    size_t i;
    for (i = 0; i < length; ++i) {
        uint8_t b = data[i];
        switch (p->state) {
        case 0: p->state = b == 0x94 ? 1 : 0; break;
        case 1: p->state = b == 0xc3 ? 2 : (b == 0x94 ? 1 : 0); break;
        case 2: p->length = (size_t)b << 8; p->state = 3; break;
        case 3:
            p->length |= b;
            p->used = 0;
            /* Empty protobufs are valid no-ops; impossible lengths restart scanning. */
            p->state = p->length && p->length <= sizeof p->payload ? 4 : 0;
            if (!p->length) callback(context, p->payload, 0);
            break;
        case 4:
            p->payload[p->used++] = b;
            if (p->used == p->length) {
                p->state = 0;
                callback(context, p->payload, p->length);
            }
            break;
        default: mt_frame_reset(p); break;
        }
    }
}
