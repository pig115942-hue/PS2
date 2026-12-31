#include "save.h"
#include <libmc.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>

static void slot_path(int slot, char *out, size_t len) {
    if (slot < 0) slot = 0;
    if (slot > 2) slot = 2;
    snprintf(out, len, "mc0:/HARVEST_HAVOC/slot%d.dat", slot);
}

static uint32_t compute_checksum(const GameWorld *w) {
    const uint8_t *p = (const uint8_t *)w;
    uint32_t sum = 2166136261u;
    size_t len = sizeof(GameWorld) - sizeof(uint32_t);
    for (size_t i = 0; i < len; i++) {
        sum ^= p[i];
        sum *= 16777619u;
    }
    return sum;
}

void save_init(void) {
    mcInit(MC_TYPE_MC);
}

int save_write_mc_slot(GameWorld *w, int slot) {
    char path[64];
    slot_path(slot, path, sizeof(path));
    w->magic = SAVE_MAGIC;
    w->version = SAVE_VERSION;
    w->checksum = compute_checksum(w);

    mcMkDir(0, 0, "HARVEST_HAVOC");
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0) return 0;

    int written = write(fd, w, sizeof(GameWorld));
    close(fd);
    return (written == (int)sizeof(GameWorld)) ? 1 : 0;
}

int save_read_mc_slot(GameWorld *w, int slot) {
    char path[64];
    GameWorld tmp;
    slot_path(slot, path, sizeof(path));

    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;

    int rd = read(fd, &tmp, sizeof(GameWorld));
    close(fd);
    if (rd != (int)sizeof(GameWorld)) return 0;
    if (tmp.magic != SAVE_MAGIC || tmp.version != SAVE_VERSION) return 0;
    if (tmp.checksum != compute_checksum(&tmp)) return 0;

    memcpy(w, &tmp, sizeof(GameWorld));
    return 1;
}

int save_write_mc(GameWorld *w) {
    return save_write_mc_slot(w, 0);
}

int save_read_mc(GameWorld *w) {
    return save_read_mc_slot(w, 0);
}
