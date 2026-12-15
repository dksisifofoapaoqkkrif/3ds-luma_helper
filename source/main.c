#include <3ds.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DETECTED 256
#define VISIBLE_ROWS 20

typedef struct {
    u64 titleId;
    const char *name;
    const char *tip;
} GameTip;

typedef struct {
    u64 titleId;
    bool isCard;
    int dbIndex;
    char titleName[32];
} DetectedGame;

static const GameTip tipDatabase[] = {
    { 0x00040000001B5000ULL, "Pokemon Ultra Sun (EUR)",
      "L+R+Start/Select = Soft Reset.\nLuma Game Patching for ROM hacks." },
    { 0x00040000001B5100ULL, "Pokemon Ultra Moon (EUR)",
      "Back up save with Checkpoint before\nonline trades or PKSM edits." },
    { 0x0004000000086400ULL, "AC: New Leaf (EUR)",
      "Install Welcome amiibo update CIA\nfor campground & MEOW coupons." },
    { 0x0004000000198F00ULL, "AC: New Leaf amiibo (EUR)",
      "L+Down+Select = Rosalina menu for\nlossless PNG screenshots." },
    { 0x0004000000030700ULL, "Mario Kart 7 (EUR)",
      "Supports CTGP-7 via Luma Game\nPatching on EUR cart & digital." },
    { 0x0004000000033600ULL, "Zelda: OoT 3D (EUR)",
      "Try Rosalina Clock+L2 on New 3DS\nfor smoother framerate in Hyrule." },
    { 0x0004000000055E00ULL, "Super Mario 3D Land (EUR)",
      "Test 3D slider & Rosalina options;\nkeep regular save backups." },
    { 0x0004000000164800ULL, "Pokemon Sun (EUR)",
      "Always back up save with Checkpoint\nbefore swapping carts or editing." },
    { 0x0004000000175E00ULL, "Pokemon Moon (EUR)",
      "Always back up save with Checkpoint\nbefore swapping carts or editing." },
    { 0x000400000011C400ULL, "Super Smash Bros. 3DS (EUR)",
      "Check Luma patches on frame drops\nand keep regular save backups." }
};

#define TIP_DB_COUNT ((int)(sizeof(tipDatabase) / sizeof(tipDatabase[0])))

static DetectedGame detected[MAX_DETECTED];
static int detectedCount = 0;
static int selectedIdx = 0;
static Result lastAmRes = -1;
static Result lastCfgRes = -1;
static char statusNote[80] = {0};

static int findTipIndex(u64 tid) {
    for (int i = 0; i < TIP_DB_COUNT; i++) {
        if (tipDatabase[i].titleId == tid) return i;
    }
    return -1;
}

static void scanGames(bool resetSelection) {
    detectedCount = 0;

    if (R_SUCCEEDED(lastAmRes)) {
        u32 cardCount = 0;
        if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_GAME_CARD, &cardCount)) && cardCount > 0) {
            u64 *cardIds = (u64 *)calloc(cardCount, sizeof(u64));
            if (cardIds) {
                if (R_SUCCEEDED(AM_GetTitleList(NULL, MEDIATYPE_GAME_CARD, cardCount, cardIds))) {
                    for (u32 i = 0; i < cardCount && detectedCount < MAX_DETECTED; i++) {
                        if (cardIds[i] == 0) continue;
                        int idx = findTipIndex(cardIds[i]);
                        DetectedGame entry = {0};
                        entry.titleId = cardIds[i];
                        entry.isCard = true;
                        entry.dbIndex = idx;
                        if (idx >= 0) {
                            snprintf(entry.titleName, sizeof(entry.titleName), "%s", tipDatabase[idx].name);
                        } else {
                            snprintf(entry.titleName, sizeof(entry.titleName), "Card %08" PRIX32,
                                     (u32)(cardIds[i] & 0xFFFFFFFFU));
                        }
                        detected[detectedCount++] = entry;
                    }
                }
                free(cardIds);
            }
        }

        u32 sdCount = 0;
        if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_SD, &sdCount)) && sdCount > 0) {
            u64 *sdIds = (u64 *)calloc(sdCount, sizeof(u64));
            if (sdIds) {
                if (R_SUCCEEDED(AM_GetTitleList(NULL, MEDIATYPE_SD, sdCount, sdIds))) {
                    for (u32 i = 0; i < sdCount && detectedCount < MAX_DETECTED; i++) {
                        if ((u32)(sdIds[i] >> 32) != 0x00040000U) continue;
                        int idx = findTipIndex(sdIds[i]);
                        DetectedGame entry = {0};
                        entry.titleId = sdIds[i];
                        entry.isCard = false;
                        entry.dbIndex = idx;
                        if (idx >= 0) {
                            snprintf(entry.titleName, sizeof(entry.titleName), "%s", tipDatabase[idx].name);
                        } else {
                            snprintf(entry.titleName, sizeof(entry.titleName), "SD %08" PRIX32,
                                     (u32)(sdIds[i] & 0xFFFFFFFFU));
                        }
                        detected[detectedCount++] = entry;
                    }
                }
                free(sdIds);
            }
        }
    }

    if (resetSelection) {
        selectedIdx = 0;
    } else if (selectedIdx >= detectedCount) {
        selectedIdx = (detectedCount > 0) ? (detectedCount - 1) : 0;
    }
}

static void drawUI(PrintConsole *top, PrintConsole *bottom) {
    consoleSelect(top);
    consoleClear();
    printf("\x1b[36mLUMA 3DS HELPER (EUR)\n"
           "--------------------\n"
           "A:Info X:Rescan START:Exit\x1b[0m\n\n");

    printf("amInit: 0x%08" PRIX32 "  cfguInit: 0x%08" PRIX32 "\n\n",
           (u32)lastAmRes, (u32)lastCfgRes);

    if (statusNote[0] != '\0') {
        printf("\x1b[33m%s\x1b[0m\n\n", statusNote);
    }

    if (detectedCount == 0) {
        printf("No titles listed.\n");
    } else {
        DetectedGame *cur = &detected[selectedIdx];
        printf("Name:   %.30s\n", cur->titleName);
        printf("Source: %s\n", cur->isCard ? "GAME CARD" : "SD CARD");
        printf("TID:    %016" PRIX64 "\n\n", cur->titleId);
        if (cur->dbIndex >= 0) {
            printf("\x1b[32mEUR Tip:\x1b[0m\n%s\n", tipDatabase[cur->dbIndex].tip);
        } else {
            printf("In-game L+Down+Select = Rosalina menu.\n");
        }
    }

    consoleSelect(bottom);
    consoleClear();
    printf("Titles [%d/%d]\n---------------------------------------\n",
           (detectedCount > 0) ? (selectedIdx + 1) : 0, detectedCount);

    int start = (selectedIdx >= VISIBLE_ROWS / 2) ? (selectedIdx - VISIBLE_ROWS / 2) : 0;
    if (start + VISIBLE_ROWS > detectedCount) start = detectedCount - VISIBLE_ROWS;
    if (start < 0) start = 0;

    for (int i = start; i < detectedCount && i < start + VISIBLE_ROWS; i++) {
        printf("%s%s%c %-21.21s %08" PRIX32 "\n",
               (i == selectedIdx) ? ">" : " ",
               detected[i].isCard ? "[C]" : "[S]",
               (detected[i].dbIndex >= 0) ? '*' : ' ',
               detected[i].titleName,
               (u32)(detected[i].titleId & 0xFFFFFFFFU));
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    gfxInitDefault();

    PrintConsole topScreen, bottomScreen;
    consoleInit(GFX_TOP, &topScreen);
    consoleInit(GFX_BOTTOM, &bottomScreen);
    hidSetRepeatParameters(18, 5);

    lastCfgRes = cfguInit();
    lastAmRes = amInit();

    scanGames(true);
    drawUI(&topScreen, &bottomScreen);

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();
        u32 kRepeat = hidKeysDownRepeat();

        if (kDown & KEY_START) break;

        bool needsRedraw = false;
        if (detectedCount > 0) {
            if (kRepeat & KEY_DOWN) {
                selectedIdx = (selectedIdx + 1) % detectedCount;
                statusNote[0] = '\0';
                needsRedraw = true;
            } else if (kRepeat & KEY_UP) {
                selectedIdx = (selectedIdx - 1 + detectedCount) % detectedCount;
                statusNote[0] = '\0';
                needsRedraw = true;
            } else if (kDown & KEY_A) {
                snprintf(statusNote, sizeof(statusNote), "Launch titles from HOME Menu");
                needsRedraw = true;
            }
        }

        if (kDown & KEY_X) {
            statusNote[0] = '\0';
            scanGames(false);
            needsRedraw = true;
        }

        if (needsRedraw) {
            drawUI(&topScreen, &bottomScreen);
        }

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    if (R_SUCCEEDED(lastCfgRes)) cfguExit();
    if (R_SUCCEEDED(lastAmRes)) amExit();
    gfxExit();
    return 0;
}
