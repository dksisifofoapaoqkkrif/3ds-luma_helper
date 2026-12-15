#include <3ds.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DETECTED 256
#define VISIBLE_ROWS 19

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
static int ghostFrame = 0;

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

static void drawGhostLuma(int frame) {
    const char *bob = (frame % 2 == 0) ? " " : "";
    const char *eyes = (frame % 4 == 3) ? "- -" : "o o";
    const char *feet = (frame % 2 == 0) ? "/ \\ / \\" : "\\ / \\ /";

    printf("\x1b[36m%s     .-------.\n", bob);
    printf("%s    /  LUMA   \\\n", bob);
    printf("%s   |  ( %s )  |\n", bob, eyes);
    printf("%s   |    ___    |\n", bob);
    printf("%s   |  /     \\  |\n", bob);
    printf("%s   ~ ~ ~ ~ ~ ~ ~\n", bob);
    printf("%s      %s\x1b[0m\n", bob, feet);
}

static void drawUI(PrintConsole *top, PrintConsole *bottom) {
    consoleSelect(top);
    consoleClear();

    printf("\x1b[1;36m==========================================\n");
    printf("       LUMA 3DS HELPER // GHOST EDITION\n");
    printf("==========================================\x1b[0m\n");

    drawGhostLuma(ghostFrame);

    printf("\x1b[37mUp/Down:Select  A:Info  X:Scan  START:Exit\x1b[0m\n");
    printf("\x1b[34m------------------------------------------\x1b[0m\n");

    if (statusNote[0] != '\0') {
        printf("\x1b[1;33m>> %s\x1b[0m\n\n", statusNote);
    }

    if (detectedCount == 0) {
        printf("\x1b[31mNo titles found.\x1b[0m \x1b[37mPress X to rescan.\x1b[0m\n");
    } else {
        DetectedGame *cur = &detected[selectedIdx];
        printf("\x1b[1;37mTitle:\x1b[0m  \x1b[1;36m%.32s\x1b[0m\n", cur->titleName);
        printf("\x1b[1;37mMedia:\x1b[0m  %s\n",
               cur->isCard ? "\x1b[1;35mGAME CARD\x1b[0m" : "\x1b[1;34mSD CARD\x1b[0m");
        printf("\x1b[1;37mTID:\x1b[0m    \x1b[33m%016" PRIX64 "\x1b[0m\n\n", cur->titleId);

        if (cur->dbIndex >= 0) {
            printf("\x1b[1;32m[EUR GAME TIP]\x1b[0m\n\x1b[37m%s\x1b[0m\n", tipDatabase[cur->dbIndex].tip);
        } else {
            printf("\x1b[1;33m[CFW TIP]\x1b[0m\n\x1b[37mPress L+Down+Select in-game for Rosalina.\x1b[0m\n");
        }
    }

    consoleSelect(bottom);
    consoleClear();
    printf("\x1b[1;35mSCANNER [%d/%d]\x1b[0m \x1b[32m(* = Tip)\x1b[0m\n");
    printf("\x1b[35m---------------------------------------\x1b[0m\n");

    int start = (selectedIdx >= VISIBLE_ROWS / 2) ? (selectedIdx - VISIBLE_ROWS / 2) : 0;
    if (start + VISIBLE_ROWS > detectedCount) start = detectedCount - VISIBLE_ROWS;
    if (start < 0) start = 0;

    for (int i = start; i < detectedCount && i < start + VISIBLE_ROWS; i++) {
        bool sel = (i == selectedIdx);
        printf("%s%s%s%c %-19.19s \x1b[33m%08" PRIX32 "\x1b[0m\n",
               sel ? "\x1b[1;33m>" : " ",
               detected[i].isCard ? "\x1b[35m[C]\x1b[0m" : "\x1b[34m[S]\x1b[0m",
               (detected[i].dbIndex >= 0) ? "\x1b[1;32m*" : " ",
               detected[i].titleName,
               sel ? "\x1b[1;37m" : "\x1b[37m",
               (u32)(detected[i].titleId & 0xFFFFFFFFU));
        if (sel) printf("\x1b[0m");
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

    u32 animTicks = 0;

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

        if (++animTicks >= 25) {
            animTicks = 0;
            ghostFrame++;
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
