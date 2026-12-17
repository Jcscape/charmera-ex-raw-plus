/* Last selected photo look. Keep the tiny record separate from HACK.INI so
 * a power loss while switching filters cannot truncate the user's settings. */
#include "fw.h"
#include "mods.h"

#define LAST_FILM_PATH "C:\\LASTFILM.DAT"

static int selected = -1, saved = -1, film_count;

void last_film_load(int count)
{
    unsigned char record[5];
    int size, fd;

    film_count = count;
    selected = saved = -1;
    fd = fw_open(LAST_FILM_PATH, O_RDONLY);
    if (fd < 0) return;
    size = fw_read(fd, record, sizeof record);
    fw_close(fd);
    if (size != 4 || record[0] != 'L' || record[1] != 'F' ||
        record[2] >= film_count || (record[2] ^ record[3]) != 0xff)
        return;
    selected = saved = record[2];
}

int last_film_get(void) { return selected; }

void last_film_select(int mode)
{
    unsigned char record[4];
    int fd, written;

    if (mode < 0 || mode >= film_count) return;
    selected = mode;
    if (saved == mode) return;

    fd = fw_open(LAST_FILM_PATH, O_CREATE_TRUNC_RW);
    if (fd < 0) return;
    /* A short write invalidates the disk record, even if it held a valid mode before. */
    saved = -1;
    record[0] = 'L';
    record[1] = 'F';
    record[2] = mode;
    record[3] = mode ^ 0xff;
    written = fw_write(fd, record, sizeof record);
    fw_delay(5);
    if (fw_close(fd) == 0 && written == sizeof record) saved = mode;
}
