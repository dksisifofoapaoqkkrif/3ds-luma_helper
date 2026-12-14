#include <3ds.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DETECTED 512
#define VISIBLE_ROWS 20

typedef struct {
    u64 titleId;
    const char *name;
    const char *tip;
} GameTip;

typedef struct {
    u64 titleId;
    bool isCard;
    bool isNdsCard;
    int dbIndex;
    char titleName[48];
} DetectedGame;

static const GameTip tipDatabase[] = {
    { 0x00040000001B5000ULL, "Pokemon Ultra Sun (EUR/WW)",
      "Hold L+R+Start/Select for soft reset.\nEnable Luma game patching for ROM hacks." },
    { 0x00040000001B5100ULL, "Pokemon Ultra Moon (EUR/WW)",
      "Back up your save with Checkpoint before\ntrading online or editing in PKSM." },
    { 0x0004000000086400ULL, "AC: New Leaf (EUR)",
      "Install the Welcome amiibo update CIA\nto unlock RV campgrounds & MEOW coupons." },
    { 0x0004000000198F00ULL, "AC: New Leaf Welcome amiibo (EUR)",
      "Press L+Down+Select for Rosalina menu\nto take lossless PNG town screenshots." },
    { 0x0004000000030700ULL, "Mario Kart 7 (EUR)",
      "Supports CTGP-7 modpack via Luma3DS\ngame patching on EUR carts & digital." },
    { 0x0004000000033600ULL, "Zelda: Ocarina of Time 3D (EUR)",
      "On New 3DS, enable Clock+L2 in Rosalina\nfor smoother 30 FPS in Hyrule Field." },
    { 0x0004000000055E00ULL, "Super Mario 3D Land (EUR)",
      "Use Rosalina / NTR cheats or 3D slider\ntrick for clear depth perception." },
    { 0x0004000000164800ULL, "Pokemon Sun (EUR/WW)",
      "Use Checkpoint for save backups before\nmodifying saves or switching cards." },
    { 0x0004000000175E00ULL, "Pokemon Moon (EUR/WW)",
      "Use Checkpoint for save backups before\nmodifying saves or switching cards." },
    { 0x000400000011C400ULL, "Super Smash Bros. 3DS (EUR)",
      "Disable New 3DS / 3D effects in Rosalina\nif you want steadier frame pacing." }
};

#define TIP_DB_COUNT ((int)(sizeof(tipDatabase) / sizeof(tipDatabase[0])))

static DetectedGame detected[MAX_DETECTED];
static int detectedCount = 0;
static int selectedIdx = 0;
static Result lastAmRes = 0;
static Result lastLaunchErr = 0;

static int findTipIndex(u64 tid) {
    for (int i = 0; i < TIP_DB_COUNT; i++) {
        if (tipDatabase[i].titleId == tid) return i;
    }
    return -1;
}

static void utf16ToAscii(const u16 *src, size_t maxChars, char *dst, size_t dstSize) {
    size_t out = 0;
    for (size_t i = 0; i < maxChars && out + 1 < dstSize; i++) {
        u16 ch = src[i];
        if (ch == 0) break;
        if (ch == '\n' || ch == '\r') {
            dst[out++] = ' ';
        } else if (ch >= 0x20 && ch < 0x7F) {
            dst[out++] = (char)ch;
        } else {
            dst[out++] = '?';
        }
    }
    while (out > 0 && dst[out - 1] == ' ') {
        out--;
    }
    dst[out] = '\0';
}

static bool readSmdhTitleName(u64 titleId, FS_MediaType media, char *outName, size_t outSize) {
    if (titleId == 0 || !outName || outSize == 0) return false;

    u32 low = (u32)(titleId & 0xFFFFFFFFULL);
    u32 high = (u32)(titleId >> 32);
    u32 pathData[3] = { low, high, media };
    FS_Path filePath = { PATH_BINARY, sizeof(pathData), pathData };

    Handle fileHandle = 0;
    Result res = FSUSER_OpenFileDirectly(&fileHandle, ARCHIVE_SAVEDATA_AND_CONTENT,
                                         filePath, FS_OPEN_READ, 0);
    if (R_FAILED(res)) {
        res = FSUSER_OpenFileDirectly(&fileHandle, ARCHIVE_SDMC,
                                      filePath, FS_OPEN_READ, 0);
        if (R_FAILED(res)) return false;
    }

    u64 fileSize = 0;
    u16 titleBuf[64] = {0};
    u32 bytesRead = 0;
    bool ok = false;

    if (R_SUCCEEDED(FSFILE_GetSize(fileHandle, &fileSize)) && fileSize >= 0x100) {
        u32 offset = 0x80 + (2 * 0x200);
        if (fileSize >= offset + sizeof(titleBuf) &&
            R_SUCCEEDED(FSFILE_Read(fileHandle, &bytesRead, offset, titleBuf, sizeof(titleBuf))) &&
            titleBuf[0] != 0) {
            utf16ToAscii(titleBuf, 64, outName, outSize);
            ok = (outName[0] != '\0');
        }
        if (!ok) {
            offset = 0x80 + (1 * 0x200);
            if (
