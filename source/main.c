#include <3ds.h>
#include <stdio.h>

typedef struct {
    const char* title;
    const char* genre;
    const char* lumaQuote;
    const char* tip1;
    const char* tip2;
} GameInfo;

// Draws a Blue Luma mascot on the top screen
void drawBlueLuma(const char* quote) {
    printf("\x1b[34;1m     /\\     \x1b[36m[ BLUE LUMA ]\x1b[0m\n");
    printf("\x1b[34;1m  __(o o)__ \x1b[0m\"%s\"\n", quote);
    printf("\x1b[34;1m  \\  ___  / \x1b[0m\n");
    printf("\x1b[34;1m   /_/ \\_\\  \x1b[0m\n");
    printf("----------------------------------------\n");
}

int main(int argc, char* argv[]) {
    gfxInitDefault();
    PrintConsole topScreen, bottomScreen;
    consoleInit(GFX_TOP, &topScreen);
    consoleInit(GFX_BOTTOM, &bottomScreen);

    GameInfo myGames[] = {
        {
            "Pokemon Ultra Sun",
            "RPG",
            "Star Bits aren't here, so catch Ultra Beasts instead!",
            "Use Roto Loto powers to boost EXP and catch rates.",
            "Hold B while running to sneak up on rare spawns."
        },
        {
            "Animal Crossing: New Leaf",
            "Life Sim",
            "Bells shine almost as bright as Star Bits!",
            "Hit rocks with a shovel daily to find the money rock.",
            "Shake trees while holding a net to catch wasps easily."
        },
        {
            "Mario Kart 7",
            "Racing",
            "Spin-boost off every jump to leave rivals behind!",
            "Hold A right after the '2' fades for a boost start.",
            "Collect 10 coins to reach your maximum top speed."
        },
        {
            "Zelda: Ocarina of Time 3D",
            "Adventure",
            "Keep your shield up—hyrule is full of surprises!",
            "Press L to target enemies and side-hop around attacks.",
            "Play Sun's Song to freeze ReDeads in place."
        }
    };

    int totalGames = sizeof(myGames) / sizeof(myGames[0]);
    int selected = 0;
    bool needsRedraw = true;

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();

        if (kDown & KEY_START) break;

        if (kDown & KEY_DOWN) {
            selected++;
            if (selected >= totalGames) selected = 0;
            needsRedraw = true;
        }

        if (kDown & KEY_UP) {
            selected--;
            if (selected < 0) selected = totalGames - 1;
            needsRedraw = true;
        }

        if (needsRedraw) {
            // --- TOP SCREEN: Blue Luma + Game Tips ---
            consoleSelect(&topScreen);
            consoleClear();
            printf("\x1b[36m=== LUNA 3DS HELPER ===\x1b[0m\n\n");

            drawBlueLuma(myGames[selected].lumaQuote);

            printf("Game: \x1b[33m%s\x1b[0m (%s)\n\n", myGames[selected].title, myGames[selected].genre);
            printf("\x1b[32m[TIP 1]\x1b[0m %s\n\n", myGames[selected].tip1);
            printf("\x1b[32m[TIP 2]\x1b[0m %s\n", myGames[selected].tip2);

            // --- BOTTOM SCREEN: Game List ---
            consoleSelect(&bottomScreen);
            consoleClear();
            printf("YOUR GAMES (D-Pad Up/Down):\n\n");

            for (int i = 0; i < totalGames; i++) {
                if (i == selected) {
                    printf(" > \x1b[33m%s\x1b[0m\n", myGames[i].title);
                } else {
                    printf("   %s\n", myGames[i].title);
                }
            }

            printf("\n--------------------------------\n");
            printf("Press START to exit.");
            needsRedraw = false;
        }

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    gfxExit();
    return 0;
}
