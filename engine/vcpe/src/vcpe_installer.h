#ifndef VCPE_INSTALLER_H
#define VCPE_INSTALLER_H
#include <stdint.h>
typedef int (*VcpeInstallProgress)(void *user,uint32_t done,uint32_t total);
/* Copy to DEST.VCPE-PART with a two-slot checkpoint. CRC and byte count validate source and resume data.
 * Progress may return nonzero to cancel; the partial copy remains resumable. 0 success, negative I/O/verify/cancel.
 * Run between frames inside the standard loading window. */
int vcpe_installer_copy(const char *source,const char *destination,const char *checkpoint,uint32_t version,
                        VcpeInstallProgress progress,void *user);
#endif
