#include <3ds.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    u64 titleIdUSA;
    u64 titleIdEUR;
    const char* title;
    const char* genre;
    const char* lumaQuote;
    const char* tip1;
    const char* tip2;
} GameInfo;

static const GameInfo tipDatabase[] = {
    {
        0x00040000001B5000ULL, 0x00040000001B5000ULL,
        "Pokemon Ultra Sun",
        "RPG",
        "Let's catch some Ultra Beasts!",
        "Use Roto Loto powers to boost\n        EXP and catch rates.",
        "Tilt the Circle Pad gently to\n        walk slowly past spawns."
    },
    {
        0x00040000001B5100ULL, 0x00040000001B5100ULL,
        "Pokemon Ultra Moon",
        "RPG",
        "Nighttime in Alola awaits!",
        "Use Roto Loto powers to boost\n        EXP and catch rates.",
        "Visit Pelago daily for free\n        beans and rare items."
    },
    {
        0x0004000000086300ULL, 0x0004000000086400ULL,
        "Animal Crossing: New Leaf",
        "Life Sim",
        "Bells shine just like Star Bits!",
        "Hit rocks with a shovel daily\n        to find the money rock.",
        "Shake trees while holding a net\n        to catch wasps easily."
    },
    {
        0x0004000000030800ULL, 0x0004000000030700ULL,
        "Mario Kart 7",
        "Racing",
        "Spin-boost off every big jump!",
        "Hold A right after the '2' fades\n        for a rocket boost start.",
        "Collect 10 coins to reach your\n        maximum top speed."
    },
    {
        0x0004000000033500ULL, 0x0004000000033600ULL,
        "Zelda: Ocarina of Time 3D",
        "Adventure",
        "Keep your shield ready, hero!",
        "Press L to target enemies and\n        side-hop around attacks.",
        "Play Sun's Song to freeze\n        ReDeads in place."
    }
};

#define DB_SIZE ((int)(sizeof(tipDatabase) / sizeof(tipDatabase[0])))
#define MAX_VISIBLE_GAMES 18

static void drawBlueLuma(const char* quote) {
    printf("\x1b[34;1m     /\\     \x1b[36m[ BLUE LUMA ]\x1b[0m\n");
    printf("\x1b[34;1m  __(o o)__ \x1b[0m\"%s\"\n", quote);
    printf("\x1b[34;1m  \\  ___  / \x1b[0m\n");
    printf("\x1b[34;1m   /_/ \\_\\  \x1b[0m\n");
    printf("--------------------------------------------------\n");
}

static void addUniqueMatch(int dbIndex, bool fromCart, int* foundIndices, bool* isCartridge, int* foundCount) {
    if (*foundCount >= DB_SIZE) return;
    for (int k = 0; k < *foundCount; k++) {
        if (foundIndices[k] == dbIndex) return;
    }
    foundIndices[*foundCount] = dbIndex;
    isCartridge[*foundCount] = fromCart;
    (*foundCount)++;
}

static bool scanMediaType(FS_MediaType mediaType, bool fromCart, int* foundIndices, bool* isCartridge, int* foundCount) {
    u32 count = 0;
    if (R_FAILED(AM_GetTitleCount(mediaType, &count))) {
        return false;
    }
    if (count == 0) {
        return true;
    }

    u64* titleIds = (u64*)malloc(count * sizeof(u64));
    if (!titleIds) {
        return false;
    }

    u32 readCount = 0;
    if (R_FAILED(AM_GetTitleList(&readCount, mediaType, count, titleIds))) {
        free(titleIds);
        return false;
    }

    for (u32 i = 0; i < readCount; i++) {
        for (int j = 0; j < DB_SIZE; j++) {
            if (titleIds[i] == tipDatabase[j].titleIdUSA || titleIds[i] == tipDatabase[j].titleIdEUR) {
                addUniqueMatch(j, fromCart, foundIndices, isCartridge, foundCount);
            }
        }
    }

    free(titleIds);
    return true;
}

static int scanInstalledGames(int* foundIndices, bool* isCartridge, bool* scanError) {
    int foundCount = 0;
    bool cartOk = true;

    bool cardInserted = false;
    if (R_SUCCEEDED(FSUSER_CardSlotIsInserted(&cardInserted)) && cardInserted) {
        cartOk = scanMediaType(MEDIATYPE_GAME_CARD, true, foundIndices, isCartridge, &foundCount);
    }

    bool sdOk = scanMediaType(MEDIATYPE_SD, false, foundIndices, isCartridge, &foundCount);
    *scanError = (!cartOk || !sdOk);
    return foundCount;
}

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    gfxInitDefault();
    fsInit();
    Result amRes = amInit();

    PrintConsole topScreen, bottomScreen;
    consoleInit(GFX_TOP, &topScreen);
    consoleInit(GFX_BOTTOM, &bottomScreen);

    int foundIndices[DB_SIZE];
    bool isCartridge[DB_SIZE];
    bool scanError = false;
    int totalFound = R_SUCCEEDED(amRes) ? scanInstalledGames(foundIndices, isCartridge, &scanError) : 0;

    int selected = 0;
    bool needsRedraw = true;

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();

        if (kDown & KEY_START) break;

        if (kDown & KEY_X) {
            scanError = false;
            totalFound = R_SUCCEEDED(amRes) ? scanInstalledGames(foundIndices, isCartridge, &scanError) : 0;
            selected = 0;
            needsRedraw = true;
        }

        if (totalFound > 0) {
            if (kDown & (KEY_DDOWN | KEY_CPAD_DOWN)) {
                selected++;
                if (selected >= totalFound) selected = 0;
                needsRedraw = true;
            }
            if (kDown & (KEY_DUP | KEY_CPAD_UP)) {
                selected--;
                if (selected < 0) selected = totalFound - 1;
                needsRedraw = true;
            }
        }

        if (needsRedraw) {
            consoleSelect(&topScreen);
            consoleClear();
            printf("\x1b[36m=== LUMA 3DS GAME SCANNER ===\x1b[0m\n\n");

            if (R_FAILED(amRes)) {
                drawBlueLuma("AM service failed to initialize!");
                printf("Could not access Title Manager (am:u).\nEnsure CIA/3DSX permissions are valid.\n");
            } else if (scanError && totalFound == 0) {
                drawBlueLuma("Oops! The scan was interrupted!");
                printf("\x1b[31;1mI could not scan the game, please try again.\x1b[0m\n\n");
                printf("Make sure your Game Card is inserted\nproperly and press \x1b[33mX\x1b[0m to rescan.");
            } else if (totalFound > 0) {
                GameInfo current = tipDatabase[foundIndices[selected]];
                drawBlueLuma(current.lumaQuote);

                if (scanError) {
                    printf("\x1b[31;1mI could not scan the game, please try again.\x1b[0m\n\n");
                }

                printf("Game: \x1b[33m%s\x1b[0m\n", current.title);
                printf("Type: %s (%s)\n\n", current.genre, isCartridge[selected] ? "Game Card" : "SD Card");
                printf("\x1b[32m[TIP 1]\x1b[0m %s\n\n", current.tip1);
                printf("\x1b[32m[TIP 2]\x1b[0m %s\n", current.tip2);
            } else {
                drawBlueLuma("I didn't spot any supported games!");
                printf("No supported games found on your\nGame Card or SD Card.\n\n");
                printf("Insert a Game Card and press \x1b[33mX\x1b[0m\nto scan again!");
            }

            consoleSelect(&bottomScreen);
            consoleClear();
            printf("DETECTED GAMES (%d found):\n\n", totalFound);

            if (totalFound == 0) {
                printf("  (None detected)\n");
            } else {
                int startIdx = (selected >= MAX_VISIBLE_GAMES) ? (selected - MAX_VISIBLE_GAMES + 1) : 0;
                int endIdx = startIdx + MAX_VISIBLE_GAMES;
                if (endIdx > totalFound) endIdx = totalFound;

                for (int i = startIdx; i < endIdx; i++) {
                    const char* tag = isCartridge[i] ? "[CART]" : "[SD]";
                    if (i == selected) {
                        printf(" > \x1b[33m%s\x1b[0m %s\n", tipDatabase[foundIndices[i]].title, tag);
                    } else {
                        printf("   %s %s\n", tipDatabase[foundIndices[i]].title, tag);
                    }
                }
            }

            printf("\x1b[28;1H----------------------------------------\n");
            printf("[D-Pad] Select  [X] Rescan  [START] Exit");
            needsRedraw = false;
        }

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    if (R_SUCCEEDED(amRes)) amExit();
    fsExit();
    gfxExit();
    return 0;
}
