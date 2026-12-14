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
                                   item->titleName, sizeof(item->titleName))) {
            return;
        }
        if (tryReadSmdhFromArchive(ARCHIVE_SDMC, item->titleId, media,
                                   item->titleName, sizeof(item->titleName))) {
            return;
        }
    }

    if (item->isNdsCard) {
        snprintf(item->titleName, sizeof(item->titleName), "DS / DSi Title");
    } else {
        snprintf(item->titleName, sizeof(item->titleName), "Unlisted 3DS Title");
    }
}

static int compareGames(const void *a, const void *b) {
    const DetectedGame *ga = (const DetectedGame *)a;
    const DetectedGame *gb = (const DetectedGame *)b;
    if (ga->isCard != gb->isCard) return ga->isCard ? -1 : 1;
    if ((ga->dbIndex >= 0) != (gb->dbIndex >= 0)) return (ga->dbIndex >= 0) ? -1 : 1;
    int nameCmp = strcmp(ga->titleName, gb->titleName);
    if (nameCmp != 0) return nameCmp;
    if (ga->titleId < gb->titleId) return -1;
    if (ga->titleId > gb->titleId) return 1;
    return 0;
}

static void scanGames(bool resetSelection) {
    detectedCount = 0;
    bool cardInserted = false;

    if (R_SUCCEEDED(FSUSER_CardSlotIsInserted(&cardInserted)) && cardInserted) {
        u32 cardCount = 0;
        bool addedCard = false;
        if (R_SUCCEEDED(lastAmRes) && R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_GAME_CARD, &cardCount)) && cardCount > 0) {
            u64 *cardIds = (u64 *)calloc(cardCount, sizeof(u64));
            if (cardIds && R_SUCCEEDED(AM_GetTitleList(NULL, MEDIATYPE_GAME_CARD, cardCount, cardIds))) {
                for (u32 i = 0; i < cardCount && detectedCount < MAX_DETECTED; i++) {
                    if (cardIds[i] == 0) continue;
                    u32 high = (u32)(cardIds[i] >> 32);
                    DetectedGame entry = {
                        .titleId = cardIds[i],
                        .isCard = true,
                        .isNdsCard = (high == 0x00048000U || high == 0x00048004U),
                        .dbIndex = findTipIndex(cardIds[i]),
                        .titleName = {0}
                    };
                    populateTitleName(&entry);
                    detected[detectedCount++] = entry;
                    addedCard = true;
                }
            }
            free(cardIds);
        }
        if (!addedCard && detectedCount < MAX_DETECTED) {
            DetectedGame entry = {
                .titleId = 0,
                .isCard = true,
                .isNdsCard = true,
                .dbIndex = -1,
                .titleName = "DS / DSi Game Card"
            };
            detected[detectedCount++] = entry;
        }
    }

    if (R_SUCCEEDED(lastAmRes)) {
        u32 sdCount = 0;
        if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_SD, &sdCount)) && sdCount > 0) {
            u64 *sdIds = (u64 *)calloc(sdCount, sizeof(u64));
            if (sdIds && R_SUCCEEDED(AM_GetTitleList(NULL, MEDIATYPE_SD, sdCount, sdIds))) {
                for (u32 i = 0; i < sdCount && detectedCount < MAX_DETECTED; i++) {
                    if ((u32)(sdIds[i] >> 32) != 0x00040000U) continue;
                    DetectedGame entry = {
                        .titleId = sdIds[i],
                        .isCard = false,
                        .isNdsCard = false,
                        .dbIndex = findTipIndex(sdIds[i]),
                        .titleName = {0}
                    };
                    populateTitleName(&entry);
                    detected[detectedCount++] = entry;
                }
            }
            free(sdIds);
        }
    }

    if (detectedCount > 1) {
        qsort(detected, (size_t)detectedCount, sizeof(DetectedGame), compareGames);
    }

    if (resetSelection) {
        selectedIdx = 0;
    } else if (selectedIdx >= detectedCount) {
        selectedIdx = (detectedCount > 0) ? (detectedCount - 1) : 0;
    }
}

static bool canLaunchDirectly(const DetectedGame *game) {
    if (!game || game->titleId == 0 || game->isNdsCard) return false;
    u32 high = (u32)(game->titleId >> 32);
    return (high == 0x00040000U);
}

static bool prepareTitleJump(const DetectedGame *game, Result *outErr) {
    if (!canLaunchDirectly(game)) {
        if (outErr) *outErr = (Result)-1;
        return false;
    }
    FS_MediaType media = game->isCard ? MEDIATYPE_GAME_CARD : MEDIATYPE_SD;
    Result res = APT_PrepareToDoApplicationJump(0, game->titleId, media);
    if (R_FAILED(res)) {
        if (outErr) *outErr = res;
        return false;
    }
    if (outErr) *outErr = 0;
    return true;
}

static void executeTitleJump(void) {
    u8 param[0x300] = {0};
    u8 hmac[0x20] = {0};
    APT_DoApplicationJump(param, sizeof(param), hmac);
}

static void drawUI(PrintConsole *top, PrintConsole *bottom) {
    consoleSelect(top);
    consoleClear();
    printf("\x1b[36m  .---.   LUMA 3DS HELPER (EUR)\n"
           " /  o  \\  ---------------------\n"
           "|  \\_/  | A:Start  X:Rescan\n"
           " \\_____/  L/R:Page Start:Exit\x1b[0m\n\n");

    if (R_FAILED(lastAmRes)) {
        printf("\x1b[31mamInit error: 0x%08" PRIX32 "\x1b[0m\n\n", (u32)lastAmRes);
    }

    if (R_FAILED(lastLaunchErr)) {
        printf("\x1b[31mLaunch error: 0x%08" PRIX32 "\n"
               "(NDS/system titles cannot jump)\x1b[0m\n\n", (u32)lastLaunchErr);
    }

    if (detectedCount == 0) {
        printf("Keine 3DS-Titel auf Card oder SD.\nModul einstecken oder X druecken.\n");
    } else {
        DetectedGame *cur = &detected[selectedIdx];
        printf("Name:   %.38s\n", cur->titleName);
        printf("Quelle: %s\n", cur->isCard ? "\x1b[35mGAME CARD\x1b[0m" : "\x1b[34mSD CARD\x1b[0m");
        if (cur->titleId != 0) {
            printf("TID:    %016" PRIX64 "\n", cur->titleId);
        } else {
            printf("TID:    N/A (DS Cartridge)\n");
        }
        printf("Start:  %s\n\n", canLaunchDirectly(cur) ? "\x1b[32mMoeglich (A)\x1b[0m" : "\x1b[33mNicht direkt\x1b[0m");

        if (cur->dbIndex >= 0) {
            printf("\x1b[32mEUR Tipp:\x1b[0m\n%s\n", tipDatabase[cur->dbIndex].tip);
        } else if (cur->isNdsCard) {
            printf("\x1b[33mDS / DSi Modul:\x1b[0m\nBeim Start Start/Select halten fuer\nnatives 1:1-Pixelbild.\n");
        } else {
            printf("\x1b[33mAllgemeiner CFW-Tipp:\x1b[0m\nIm Spiel L+Unten+Select fuer Rosalina\n(Screenshots, N3DS-Clock).\n");
        }
    }

    consoleSelect(bottom);
    consoleClear();
    printf("Titel [%d/%d] (* = EUR Tipp)\n---------------------------------------\n",
           (detectedCount > 0) ? (selectedIdx + 1) : 0, detectedCount);

    int start = (selectedIdx >= VISIBLE_ROWS / 2) ? (selectedIdx - VISIBLE_ROWS / 2) : 0;
    if (start + VISIBLE_ROWS > detectedCount) start = detectedCount - VISIBLE_ROWS;
    if (start < 0) start = 0;

    for (int i = start; i < detectedCount && i < start + VISIBLE_ROWS; i++) {
        char idBuf[12];
        if (detected[i].titleId != 0) {
            snprintf(idBuf, sizeof(idBuf), "%08" PRIX32, (u32)(detected[i].titleId & 0xFFFFFFFFU));
        } else {
            snprintf(idBuf, sizeof(idBuf), "NDS-CART");
        }
        printf("%s%s%c %-21.21s %s\n",
               (i == selectedIdx) ? ">" : " ",
               detected[i].isCard ? "[C]" : "[S]",
               (detected[i].dbIndex >= 0) ? '*' : ' ',
               detected[i].titleName,
               idBuf);
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    osSetSpeedupEnable(true);
    gfxInitDefault();
    gfxSetDoubleBuffering(GFX_TOP, false);
    gfxSetDoubleBuffering(GFX_BOTTOM, false);
    gfxFlushBuffers();
    gspWaitForVBlank();

    lastAmRes = amInit();
    lastCfgRes = cfguInit();
    if (R_SUCCEEDED(lastCfgRes)) {
        u8 lang = 0;
        if (R_SUCCEEDED(CFGU_GetSystemLanguage(&lang))) {
            systemLang = lang;
        }
    }

    PrintConsole topScreen, bottomScreen;
    consoleInit(GFX_TOP, &topScreen);
    consoleInit(GFX_BOTTOM, &bottomScreen);
    hidSetRepeatParameters(18, 5);

    bool lastCardState = false;
    FSUSER_CardSlotIsInserted(&lastCardState);
    scanGames(true);
    drawUI(&topScreen, &bottomScreen);

    u32 pollFrames = 0;
    int settleFrames = 0;
    bool jumpReady = false;

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();
        u32 kRepeat = hidKeysDownRepeat();

        if (kDown & KEY_START) break;

        bool needsRedraw = false;
        if (detectedCount > 0) {
            if (kRepeat & KEY_DOWN) {
                selectedIdx = (selectedIdx + 1) % detectedCount;
                lastLaunchErr = 0;
                needsRedraw = true;
            } else if (kRepeat & KEY_UP) {
                selectedIdx = (selectedIdx - 1 + detectedCount) % detectedCount;
                lastLaunchErr = 0;
                needsRedraw = true;
            } else if (kRepeat & (KEY_RIGHT | KEY_R)) {
                selectedIdx = (selectedIdx + 10 >= detectedCount) ? (detectedCount - 1) : (selectedIdx + 10);
                lastLaunchErr = 0;
                needsRedraw = true;
            } else if (kRepeat & (KEY_LEFT | KEY_L)) {
                selectedIdx = (selectedIdx - 10 < 0) ? 0 : (selectedIdx - 10);
                lastLaunchErr = 0;
                needsRedraw = true;
            } else if (kDown & KEY_A) {
                Result jumpErr = 0;
                if (prepareTitleJump(&detected[selectedIdx], &jumpErr)) {
                    jumpReady = true;
                    break;
                } else {
                    lastLaunchErr = jumpErr;
                    needsRedraw = true;
                }
            }
        }

        if (kDown & KEY_X) {
            lastLaunchErr = 0;
            scanGames(false);
            needsRedraw = true;
        }

        if (settleFrames > 0) {
            if (--settleFrames == 0) {
                lastLaunchErr = 0;
                scanGames(true);
                needsRedraw = true;
            }
        } else if (++pollFrames >= 15) {
            pollFrames = 0;
            bool curCardState = false;
            if (R_SUCCEEDED(FSUSER_CardSlotIsInserted(&curCardState)) && curCardState != lastCardState) {
                lastCardState = curCardState;
                settleFrames = 30;
            }
        }

        if (needsRedraw) {
            drawUI(&topScreen, &bottomScreen);
        }

        gfxFlushBuffers();
        gspWaitForVBlank();
    }

    if (R_SUCCEEDED(lastCfgRes)) cfguExit();
    if (R_SUCCEEDED(lastAmRes)) amExit();
    gfxExit();
    osSetSpeedupEnable(false);

    if (jumpReady) {
        executeTitleJump();
    }

    return 0;
}
