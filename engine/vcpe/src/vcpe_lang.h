/* Validated zero-copy VCLG language pack. Little-endian u32 header:
 * magic,version=1,kit,count; sorted records {key,kind,offset,size} (16 bytes).
 * kind 0 = NUL-terminated UTF-8 (size includes NUL); kind 1 = opaque image data.
 * Pack memory stays owned by caller. Lookup may fall back to a base-language pack. */
#ifndef VCPE_LANG_H
#define VCPE_LANG_H
#include <stddef.h>
#include <stdint.h>
typedef struct VcpeLang { const unsigned char *data; size_t bytes; uint32_t count; const struct VcpeLang *fallback; } VcpeLang;
typedef struct { const void *data; uint32_t size,kind; } VcpeLangValue;
uint32_t vcpe_lang_key(const char *key);
int vcpe_lang_open(VcpeLang *l,const void *data,size_t size,uint32_t kit,const VcpeLang *fallback);
int vcpe_lang_find(const VcpeLang *l,uint32_t key,VcpeLangValue *out);
const char *vcpe_lang_text(const VcpeLang *l,const char *key,const char *fallback);
/* Mixed text/image runs use a consumer measure callback; shared auto-shrink. */
typedef struct { uint32_t key,color; float scale; } VcpeLangRun;
float vcpe_lang_fit(const VcpeLang *l,const VcpeLangRun *runs,int count,float width,float min_scale,float (*measure)(void *,const VcpeLangValue *),void *user);
#endif
