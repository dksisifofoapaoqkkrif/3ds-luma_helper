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

    // Standard SMDH ist 0x36C0 Bytes; der Short Title liegt bei Offset 0x80 + lang*0x200 (0x80 Bytes = 64 u16)
    u64 fileSize = 0;
    u16 titleBuf[64] = {0};
    u32 bytesRead = 0;
    bool ok = false;

    if (R_SUCCEEDED(FSFILE_GetSize(fileHandle, &fileSize)) && fileSize >= 0x100) {
        // Sprach-Slot 1 = Englisch, Slot 2 = Deutsch (Fallback auf 1 falls leer)
        u32 offset = 0x80 + (2 * 0x200);
        if (fileSize >= offset + sizeof(titleBuf) &&
            R_SUCCEEDED(FSFILE_Read(fileHandle, &bytesRead, offset, titleBuf, sizeof(titleBuf))) &&
            titleBuf[0] != 0) {
            utf16ToAscii(titleBuf, 64, outName, outSize);
            ok = (outName[0] != '\0');
        }
        if (!ok) {
            offset = 0x80 + (1 * 0x200);
            if (fileSize >= offset + sizeof(titleBuf) &&
                R_SUCCEEDED(FSFILE_Read(fileHandle, &bytesRead, offset, titleBuf, sizeof(titleBuf))) &&
                titleBuf[0] != 0) {
                utf16ToAscii(titleBuf, 64, outName, outSize);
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

    FS_MediaType media = item->isCard ? MEDIATYPE_GAME_CARD : MEDIATYPE_SD;
    if (readSmdhTitleName(item->titleId, media, item->titleName, sizeof(item->titleName))) {
        return;
    }

    if (item->isNdsCard) {
        snprintf(item->titleName, sizeof(item->titleName), "DS / DSi Title");
    } else {
        snprintf(item->titleName, sizeof(item->titleName), "Unlisted Title");
    }
}

static int compareGames(const void *a, const void *b) {
    const DetectedGame *ga = (const DetectedGame *)a;
    const DetectedGame *gb = (const DetectedGame *)b;
    if (ga->isCard != gb->isCard) return ga->isCard ? -1 : 1;
    if ((ga->dbIndex >= 0) != (gb->dbIndex >= 0)) return (ga->dbIndex >= 0) ? -1 : 1;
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
        if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_GAME_CARD, &cardCount)) && cardCount > 0) {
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

static bool prepareTitleJump(const DetectedGame *game, Result *outErr) {
    if (!game || game->titleId == 0) {
        if (outErr) *outErr = -1;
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
    printf("\x1b[36m     .---.     LUMA 3DS HELPER (EUR)\n"
           "    /  o  \\    -----------------------\n"
           "   |  \\_/  |   A: Launch   | X: Rescan\n"
           "    \\_____/    Up/Dn/L/R   | Start: Exit\x1b[0m\n\n");

    if (R_FAILED(lastAmRes)) {
        printf("\x1b[31mError: amInit failed (0x%08" PRIX32 ")\x1b[0m\n"
               "Check RSF ServiceAccessControl (am:u).\n\n", (u32)lastAmRes);
    }

    if (R_FAILED(lastLaunchErr)) {
        printf("\x1b[31mLaunch failed: 0x%08" PRIX32 "\x1b[0m\n\n", (u32)lastLaunchErr);
    }

    if (detectedCount == 0) {
        printf("No 3DS titles found on Game Card or SD.\nInsert a 3DS cart or press X to rescan.\n");
    } else {
        DetectedGame *cur = &detected[selectedIdx];
        printf("Title:    %s\n", cur->titleName);
        printf("Source:   %s\n", cur->isCard ? "\x1b[35mGAME CARD\x1b[0m" : "\x1b[34mSD CARD\x1b[0m");
        if (cur->titleId != 0) {
            printf("Title ID: %016" PRIX64 "\n\n", cur->titleId);
        } else {
            printf("Title ID: N/A (DS Cartridge)\n\n");
        }

        if (cur->dbIndex >= 0) {
            printf("\x1b[32mEUR Homebrew Tip:\x1b[0m\n%s\n", tipDatabase[cur->dbIndex].tip);
        } else if (cur->isNdsCard) {
            printf("\x1b[33mNintendo DS / DSi Cartridge\x1b[0m\n\n"
                   "DS Mode Tip:\nHold Start or Select while booting to\nrun in native 1:1 DS pixel resolution.\n");
        } else {
            printf("\x1b[33mUnlisted 3DS Application\x1b[0m\n\n"
                   "General Tip:\nPress L+Down+Select in-game to open the\nLuma3DS Rosalina menu (cheats/screen).\n");
        }
    }

    consoleSelect(bottom);
    consoleClear();
    printf("Titles [%d/%d] (* = EUR Tip)\n---------------------------------------\n",
           (detectedCount > 0) ? (selectedIdx + 1) : 0, detectedCount);

    int start = (selectedIdx >= VISIBLE_ROWS / 2) ? (selectedIdx - VISIBLE_ROWS / 2) : 0;
    if (start + VISIBLE_ROWS > detectedCount) start = detectedCount - VISIBLE_ROWS;
    if (start < 0) start = 0;

    for (int i = start; i < detectedCount && i < start + VISIBLE_ROWS; i++) {
        char idBuf[16];
        if (detected[i].titleId != 0) {
            snprintf(idBuf, sizeof(idBuf), "%08" PRIX32, (u32)(detected[i].titleId & 0xFFFFFFFFU));
        } else {
            snprintf(idBuf, sizeof(idBuf), "NDS-CART");
        }
        printf("%s%s%c %-22.22s %s\n",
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

    if (R_SUCCEEDED(lastAmRes)) amExit();
    gfxExit();
    osSetSpeedupEnable(false);

    if (jumpReady) {
        executeTitleJump();
    }

    return 0;
}
