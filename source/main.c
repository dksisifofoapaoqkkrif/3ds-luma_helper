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
    char titleName[40];
} DetectedGame;

static const GameTip tipDatabase[] = {
    { 0x00040000001B5000ULL, "Pokemon Ultra Sun (EUR)",
      "L+R+Start/Select = Soft Reset.\nLuma Game Patching fuer ROM Hacks aktivieren." },
    { 0x00040000001B5100ULL, "Pokemon Ultra Moon (EUR)",
      "Spielstand vor Online-Tausch oder PKSM\nmit Checkpoint sichern." },
    { 0x0004000000086400ULL, "AC: New Leaf (EUR)",
      "Welcome amiibo Update-CIA installieren,\num Wohnmobile & MEOW-Coupons zu nutzen." },
    { 0x0004000000198F00ULL, "AC: New Leaf amiibo (EUR)",
      "L+Unten+Select = Rosalina-Menue fuer\nverlustfreie PNG-Screenshots." },
    { 0x0004000000030700ULL, "Mario Kart 7 (EUR)",
      "Unterstuetzt CTGP-7 per Luma Game Patching\nauf EUR-Modul und digital." },
    { 0x0004000000033600ULL, "Zelda: OoT 3D (EUR)",
      "Auf New 3DS per Rosalina Clock+L2 fuer\nglaettere Framerate in Hyrule testen." },
    { 0x0004000000055E00ULL, "Super Mario 3D Land (EUR)",
      "3D-Regler und Rosalina-Optionen testen\nund Spielstaende regelmaessig sichern." },
    { 0x0004000000164800ULL, "Pokemon Sun (EUR)",
      "Vor Save-Edits oder Modulwechsel immer\nBackup mit Checkpoint anlegen." },
    { 0x0004000000175E00ULL, "Pokemon Moon (EUR)",
      "Vor Save-Edits oder Modulwechsel immer\nBackup mit Checkpoint anlegen." },
    { 0x000400000011C400ULL, "Super Smash Bros. 3DS (EUR)",
      "Bei Frame-Drops Luma-Patches pruefen\nund Saves regelmaessig sichern." }
};

#define TIP_DB_COUNT ((int)(sizeof(tipDatabase) / sizeof(tipDatabase[0])))

static DetectedGame detected[MAX_DETECTED];
static int detectedCount = 0;
static int selectedIdx = 0;
static Result lastAmRes = 0;
static Result lastCfgRes = 0;
static Result lastLaunchErr = 0;
static u8 systemLang = CFG_LANGUAGE_EN;

static int findTipIndex(u64 tid) {
    for (int i = 0; i < TIP_DB_COUNT; i++) {
        if (tipDatabase[i].titleId == tid) return i;
    }
    return -1;
}

static void utf16ToSafeAscii(const u16 *src, size_t maxChars, char *dst, size_t dstSize) {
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

static bool tryReadSmdhFromArchive(FS_ArchiveID archiveId, u64 titleId, FS_MediaType media,
                                   char *outName, size_t outSize) {
    u32 low = (u32)(titleId & 0xFFFFFFFFULL);
    u32 high = (u32)(titleId >> 32);
    u32 pathData[3] = { low, high, media };
    FS_Path archivePath = { PATH_EMPTY, 0, NULL };
    FS_Path filePath = { PATH_BINARY, sizeof(pathData), pathData };

    Handle fileHandle = 0;
    if (R_FAILED(FSUSER_OpenFileDirectly(&fileHandle, archiveId, archivePath, filePath, FS_OPEN_READ, 0))) {
        return false;
    }

    u64 fileSize = 0;
    u16 titleBuf[64] = {0};
    u32 bytesRead = 0;
    bool ok = false;

    if (R_SUCCEEDED(FSFILE_GetSize(fileHandle, &fileSize)) && fileSize >= 0x100) {
        int langsToTry[2] = { (int)systemLang, CFG_LANGUAGE_EN };
        for (int idx = 0; idx < 2 && !ok; idx++) {
            int lang = langsToTry[idx];
            if (lang < 0 || lang > 15) continue;
            u32 offset = 0x80U + ((u32)lang * 0x200U);
            memset(titleBuf, 0, sizeof(titleBuf));
            if (fileSize >= offset + sizeof(titleBuf) &&
                R_SUCCEEDED(FSFILE_Read(fileHandle, &bytesRead, offset, titleBuf, sizeof(titleBuf))) &&
                titleBuf[0] != 0) {
                utf16ToSafeAscii(titleBuf, 64, outName, outSize);
                ok = (outName[0] != '\0');
            }
        }
    }

    FSFILE_Close(fileHandle);
    return ok;
}

static void populateTitleName(DetectedGame *item) {
    if (!item) return;

    if (item->dbIndex >= 0) {
        snprintf(item->titleName, sizeof(item->titleName), "%s", tipDatabase[item->dbIndex].name);
        return;
    }

    if (item->isNdsCard && item->titleId == 0) {
        snprintf(item->titleName, sizeof(item->titleName), "DS / DSi Game Card");
        return;
    }

    if (item->titleId != 0) {
        FS_MediaType media = item->isCard ? MEDIATYPE_GAME_CARD : MEDIATYPE_SD;
        if (tryReadSmdhFromArchive(ARCHIVE_SAVEDATA_AND_CONTENT, item->titleId, media,
                                   item->titleName, sizeof
