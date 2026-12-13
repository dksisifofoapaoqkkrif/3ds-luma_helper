#include <3ds.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_DETECTED 128
#define TIP_DB_COUNT 6
#define VISIBLE_ROWS 20

typedef struct { u64 titleId; const char *name; const char *tip; } GameTip;
typedef struct { u64 titleId; bool isCard; bool isNdsCard; int dbIndex; } DetectedGame;

static const GameTip tipDatabase[TIP_DB_COUNT] = {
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
      "On New 3DS, enable Clock+L2 in Rosalina\nfor smoother 30 FPS in Hyrule Field." }
};

static DetectedGame detected[MAX_DETECTED];
static int detectedCount = 0, selectedIdx = 0;
static volatile bool wokeFromSleep = false;

static void aptEventHook(APT_HookType hook, void *param) {
    (void)param;
    if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP) wokeFromSleep = true;
}

static int findTipIndex(u64 tid) {
    for (int i = 0; i < TIP_DB_COUNT; i++) if (tipDatabase[i].titleId == tid) return i;
    return -1;
}

static int compareGames(const void *a, const void *b) {
    const DetectedGame *ga = (const DetectedGame *)a, *gb = (const DetectedGame *)b;
    if (ga->isCard != gb->isCard) return ga->isCard ? -1 : 1;
    if ((ga->dbIndex >= 0) != (gb->dbIndex >= 0)) return (ga->dbIndex >= 0) ? -1 : 1;
    if (ga->titleId < gb->titleId) return -1;
    if (ga->titleId > gb->titleId) return 1;
    return 0;
}

static void scanGames(void) {
    detectedCount = 0;
    bool cardInserted = false;
    if (R_SUCCEEDED(FSUSER_CardSlotIsInserted(&cardInserted)) && cardInserted) {
        u32 cardCount = 0;
        bool addedCard = false;
        if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_GAME_CARD, &cardCount)) && cardCount > 0) {
            if (cardCount > 8) cardCount = 8;
            u64 cardIds[8] = {0};
            if (R_SUCCEEDED(AM_GetTitleList(NULL, MEDIATYPE_GAME_CARD, cardCount, cardIds))) {
                for (u32 i = 0; i < cardCount && detectedCount < MAX_DETECTED; i++) {
                    if (cardIds[i] == 0) continue;
                    u32 high = (u32)(cardIds[i] >> 32);
                    detected[detectedCount++] = (DetectedGame){
                        cardIds[i], true, (high == 0x00048000U || high == 0x00048004U), findTipIndex(cardIds[i])
                    };
                    addedCard = true;
                }
            }
        }
        if (!addedCard && detectedCount < MAX_DETECTED)
            detected[detectedCount++] = (DetectedGame){ 0, true, true, -1 };
    }
    u32 sdCount = 0;
    if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_SD, &sdCount)) && sdCount > 0) {
        u64 *sdIds = (u64 *)calloc(sdCount, sizeof(u64));
        if (sdIds && R_SUCCEEDED(AM_GetTitleList(NULL, MEDIATYPE_SD, sdCount, sdIds))) {
            for (u32 i = 0; i < sdCount && detectedCount < MAX_DETECTED; i++) {
                if ((u32)(sdIds[i] >> 32) != 0x00040000U) continue;
                detected[detectedCount++] = (DetectedGame){ sdIds[i], false, false, findTipIndex(sdIds[i]) };
            }
        }
        free(sdIds);
    }
    if (detectedCount > 1) qsort(detected, (size_t)detectedCount, sizeof(DetectedGame), compareGames);
    if (selectedIdx >= detectedCount) selectedIdx = (detectedCount > 0) ? (detectedCount - 1) : 0;
}

static void drawUI(PrintConsole *top, PrintConsole *bottom) {
    consoleSelect(top);
    consoleClear();
    printf("\x1b[36m     .---.     LUMA 3DS HELPER (EUR)\n"
           "    /  o  \\    -----------------------\n"
           "   |  \\_/  |   D-Pad: Move | X: Rescan\n"
           "    \\_____/    L/R: Page   | Start: Exit\x1b[0m\n\n");
    if (detectedCount == 0) {
        printf("No 3DS titles found on Game Card or SD.\nInsert a 3DS cart or press X to rescan.\n");
    } else {
        DetectedGame *cur = &detected[selectedIdx];
        printf("Source:   %s\n", cur->isCard ? "\x1b[35mGAME CARD\x1b[0m" : "\x1b[34mSD CARD\x1b[0m");
        if (cur->titleId != 0) printf("Title ID: %016" PRIX64 "\n\n", cur->titleId);
        else printf("Title ID: N/A (DS Cartridge)\n\n");
        if (cur->dbIndex >= 0) {
            printf("\x1b[32m%s\x1b[0m\n\nEUR Homebrew Tip:\n%s\n",
                   tipDatabase[cur->dbIndex].name, tipDatabase[cur->dbIndex].tip);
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
        const char *label = (detected[i].dbIndex >= 0) ? tipDatabase[detected[i].dbIndex].name
                          : (detected[i].isNdsCard ? "DS / DSi Game Card" : "Unlisted Title");
        char idBuf[16];
        if (detected[i].titleId != 0) snprintf(idBuf, sizeof(idBuf), "%08" PRIX32, (u32)(detected[i].titleId & 0xFFFFFFFFU));
        else snprintf(idBuf, sizeof(idBuf), "NDS-CART");
        printf("%s%s%c %-22.22s %s\n", (i == selectedIdx) ? ">" : " ",
               detected[i].isCard ? "[C]" : "[S]", (detected[i].dbIndex >= 0) ? '*' : ' ', label, idBuf);
    }
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    osSetSpeedupEnable(true);
    gfxInitDefault();
    gfxSetDoubleBuffering(GFX_TOP, false);
    gfxSetDoubleBuffering(GFX_BOTTOM, false);
    Result amRes = amInit();
    APT_HookCookie hookCookie = {0};
    aptHook(&hookCookie, aptEventHook, NULL);
    PrintConsole topScreen, bottomScreen;
    consoleInit(GFX_TOP, &topScreen);
    consoleInit(GFX_BOTTOM, &bottomScreen);
    hidSetRepeatParameters(18, 5);
    bool lastCardState = false;
    FSUSER_CardSlotIsInserted(&lastCardState);
    scanGames();
    drawUI(&topScreen, &bottomScreen);
    u32 pollFrames = 0;
    int settleFrames = 0;
    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown(), kRepeat = hidKeysDownRepeat();
        if (kDown & KEY_START) break;
        bool needsRedraw = false;
        if (wokeFromSleep) {
            wokeFromSleep = false;
            FSUSER_CardSlotIsInserted(&lastCardState);
            scanGames();
            needsRedraw = true;
        }
        if (detectedCount > 0) {
            if (kRepeat & KEY_DOWN) { selectedIdx = (selectedIdx + 1) % detectedCount; needsRedraw = true; }
            else if (kRepeat & KEY_UP) { selectedIdx = (selectedIdx - 1 + detectedCount) % detectedCount; needsRedraw = true; }
            else if (kRepeat & (KEY_RIGHT | KEY_R)) {
                selectedIdx = (selectedIdx + 10 >= detectedCount) ? (detectedCount - 1) : (selectedIdx + 10);
                needsRedraw = true;
            } else if (kRepeat & (KEY_LEFT | KEY_L)) {
                selectedIdx = (selectedIdx - 10 < 0) ? 0 : (selectedIdx - 10);
                needsRedraw = true;
            }
        }
        if (kDown & KEY_X) { scanGames(); needsRedraw = true; }
        if (settleFrames > 0) {
            if (--settleFrames == 0) { scanGames(); needsRedraw = true; }
        } else if (++pollFrames >= 15) {
            pollFrames = 0;
            bool curCardState = false;
            if (R_SUCCEEDED(FSUSER_CardSlotIsInserted(&curCardState)) && curCardState != lastCardState) {
                lastCardState = curCardState;
                settleFrames = 30;
            }
        }
        if (needsRedraw) drawUI(&topScreen, &bottomScreen);
        gfxFlushBuffers();
        gspWaitForVBlank();
    }
    aptUnhook(&hookCookie);
    if (R_SUCCEEDED(amRes)) amExit();
    gfxExit();
    osSetSpeedupEnable(false);
    return 0;
}
