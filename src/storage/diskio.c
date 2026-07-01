// src/storage/diskio.c — FatFS diskio glue for GuitarMan.
//   pdrv 0 = USB mass-storage (the only volume). ROM songs are C string literals,
//   not on a filesystem, so there is no ramdisk volume.
#include "ff.h"
#include "diskio.h"
#include "usb_msc.h"

DSTATUS disk_status(BYTE pdrv) {
    return (pdrv == 0 && usb_msc_ready()) ? 0 : STA_NODISK;
}

DSTATUS disk_initialize(BYTE pdrv) {
    return disk_status(pdrv);
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !usb_msc_ready()) return RES_NOTRDY;
    return usb_msc_read((uint32_t)sector, count, buff) == MSC_OK ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !usb_msc_ready()) return RES_NOTRDY;
    return usb_msc_write((uint32_t)sector, count, buff) == MSC_OK ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    if (pdrv != 0 || !usb_msc_ready()) return RES_NOTRDY;
    switch (cmd) {
        case CTRL_SYNC:        return RES_OK;
        case GET_SECTOR_COUNT: *(LBA_t *)buff = usb_msc_block_count();        return RES_OK;
        case GET_SECTOR_SIZE:  *(WORD  *)buff = (WORD)usb_msc_block_size();   return RES_OK;
        case GET_BLOCK_SIZE:   *(DWORD *)buff = 1;                            return RES_OK;
        default:               return RES_PARERR;
    }
}

// FatFS is built with FF_FS_NORTC=1, so this is never actually called; provide it
// for completeness (ff.h declares it). Fixed timestamp: 2025-01-01 00:00:00.
DWORD get_fattime(void) {
    return ((DWORD)(2025 - 1980) << 25) | ((DWORD)1 << 21) | ((DWORD)1 << 16);
}
