#include <3ds.h>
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

// Known 3DS Title IDs (USA & EUR) + Luma Tips
GameInfo tipDatabase[] = {
    {
        0x00040000001B5000ULL, 0x00040000001B5000ULL, // Region-free ID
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

#define DB_SIZE (sizeof(tipDatabase) / sizeof(tipDatabase[0]))

void drawBlueLuma(const char* quote) {
    printf("\x1b[34;1m     /\\     \x1b[36m[ BLUE LUMA ]\x1b[0m\n");
    printf("\x1b[34;1m  __(o o)__ \x1b[0m\"%s\"\n", quote);
    printf("\x1b[34;1m  \\  ___  / \x1b[0m\n");
    printf("\x1b[34;1m   /_/ \\_\\  \x1b[0m\n");
    printf("--------------------------------------------------\n");
}

int scanInstalledGames(int* foundIndices, bool* isCartridge) {
    int foundCount = 0;

    // 1. Scan Game Card slot
    u32 cartCount = 0;
    AM_GetTitleCount(MEDIATYPE_GAME_CARD, &cartCount);
    if (cartCount > 0) {
        u64 cartIds[4];
        AM_GetTitleList(NULL, MEDIATYPE_GAME_CARD, 4, cartIds);
        for (u32 i = 0; i < cartCount; i++) {
            for (int j = 0; j < DB_SIZE; j++) {
                if (cartIds[i] == tipDatabase[j].titleIdUSA || cartIds[i] == tipDatabase[j].titleIdEUR) {
                    foundIndices[foundCount] = j;
                    isCartridge[foundCount] = true;
                    foundCount++;
                }
            }
        }
    }

    // 2. Scan SD Card installed games
    u32 sdCount = 0;
    AM_GetTitleCount(MEDIATYPE_SD, &sdCount);
    if (sdCount > 0) {
        u64* sdIds = (u64*)malloc(sdCount * sizeof(u64));
        if (sdIds) {
            AM_GetTitleList(NULL, MEDIATYPE_SD, sdCount, sdIds);
            for (u32 i = 0; i < sdCount; i++) {
                for (int j = 0; j < DB_SIZE; j++) {
                    if (sdIds[i] == tipDatabase[j].titleIdUSA || sdIds[i] == tipDatabase[j].titleIdEUR) {
                        // Avoid duplicates if already detected on cartridge
                        bool alreadyAdded = false;
                        for (int k = 0; k < foundCount; k++) {
                            if (foundIndices[k] == j) alreadyAdded = true;
                        }
                        if (!alreadyAdded) {
                            foundIndices[foundCount] = j;
                            isCartridge[foundCount] = false;
                            foundCount++;
                        }
                    }
                }
            }
            free(sdIds);
        }
    }

    return foundCount;
}

int main(int argc, char* argv[]) {
    gfxInitDefault();
    amInit(); // Initialize Application Manager to scan games

    PrintConsole topScreen, bottomScreen;
    consoleInit(GFX_TOP, &topScreen);
    consoleInit(GFX_BOTTOM, &bottomScreen);

    int foundIndices[DB_SIZE];
    bool isCartridge[DB_SIZE];
    int totalFound = scanInstalledGames(foundIndices, isCartridge);

    int selected = 0;
    bool needsRedraw = true;

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();

        if (kDown & KEY_START) break;

        // Press X to rescan (e.g. after inserting a Game Card)
        if (kDown & KEY_X) {
            totalFound = scanInstalledGames(foundIndices, isCartridge);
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

            if (totalFound > 0) {
                GameInfo current = tipDatabase[foundIndices[selected]];
                drawBlueLuma(current.lumaQuote);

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
                for (int i = 0; i < totalFound; i++) {
                    const char* tag = isCartridge[i] ? "[CART]" : "[SD]";
                    if (i == selected) {
                        printf(" > \x1b[33m%s\x1b[0m %s\n", tipDatabase[foundIndices[i]].title, tag);
                    } else {
                        printf("   %s %s\n", tipDatabase[foundIndices[i]].title, tag);
                    }
                }
            }

            printf("\n----------------------------------------\n");
            printf("[D-Pad] Select  [X] Rescan  [START] Exit");
            needsRedraw = false;
        }

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    amExit();
    gfxExit();
    return 0;
}
