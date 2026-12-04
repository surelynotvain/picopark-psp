#ifndef VCPE_VERIFY_H
#define VCPE_VERIFY_H
#include <stdint.h>
/* Streams a regular file in a fixed 4 KiB buffer; output set only on success. */
int vcpe_verify_file(const char *path,uint32_t expected_size,uint32_t expected_crc,uint32_t *actual_size,uint32_t *actual_crc);
#endif
