//-------------------------------------------------------------------------
/*
Copyright (C) 2010-2019 EDuke32 developers and contributors
Copyright (C) 2019 sirlemonhead, Nuke.YKT

This file is part of PCExhumed.

PCExhumed is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License version 2
as published by the Free Software Foundation.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
*/
//-------------------------------------------------------------------------

#include "compat.h"
#include "build.h"
#include "exhumed.h"
#include "typedefs.h"
#include "player.h"
#include "sequence.h"
#include "menu.h"
#include "names.h"
#include "engine.h"
#include "keyboard.h"
#include "status.h"
#include "random.h"
#include "sound.h"
#include "names.h"
#include "init.h"
#include "input.h"
#include "gun.h"
#include "view.h"
#include "object.h"
#include "light.h"
#include "cd.h"
#include "config.h"
#include "save.h"

#include <assert.h>

#ifdef __WATCOMC__
#include <stdlib.h>
#endif

#define kSaveFileName       "savgamea.sav"
#define kMaxSaveSlots		5
#define kMaxSaveSlotChars	25

GameStat GameStats;

short nCinemaSeen[30];

// this might be static within the DoPlasma function?
uint8_t plasmaBuffer[25600];

uint8_t energytile[66 * 66] = {0};

uint8_t cinemapal[768];
short nLeft[50] = {0};
int line;

short SavePosition = -1;

uint8_t *cur;
uint8_t *dest;

unsigned int nSmokeBottom;
unsigned int nSmokeRight;
unsigned int nSmokeTop;
unsigned int nSmokeLeft;

unsigned int nRandom = 0x41C6167E;
int dword_9AB57 = 0x1F;
short word_9AB5B = 0;

int keytimer = 0;

int plasma_A[5] = {0};
int plasma_B[5] = {0};
int plasma_C[5] = {0};

#ifdef PCEXHUMED_GAMESTATION_GO
// volume lives under OPTIONS -> SOUND SETUP, so the main menu has no VOLUME item;
// SAVE GAME ('S') only appears in the in-game menu
short nMenuKeys[] = { sc_N, sc_S, sc_L, sc_M, sc_O, sc_Q, sc_None };
#else
short nMenuKeys[] = { sc_N, sc_L, sc_M, sc_V, sc_O, sc_Q, sc_None };
#endif // select a menu item using the keys. 'N' for New Gane, 'V' for voume etc. 'M' picks Training for some reason...

int zoomsize = 0;

void menu_ResetKeyTimer();

enum {
    kMenuNewGame = 0,
#ifdef PCEXHUMED_GAMESTATION_GO
    kMenuSaveGame,
#endif
    kMenuLoadGame,
    kMenuTraining,
#ifndef PCEXHUMED_GAMESTATION_GO
    kMenuVolume,
#endif
    kMenuOptions,
    kMenuQuitGame,
    kMenuMaxItems
};

// Runtime-built "OPTIONS" title: the stock menu has no such item, so the
// tile is composed from letters of the existing menu title tiles.
#define kMenuOptionsTile 4091
#define kMenuSaveGameTile 4090

static int menu_GetItemTile(int nItem)
{
    switch (nItem)
    {
#ifdef PCEXHUMED_GAMESTATION_GO
        case kMenuSaveGame: return waloff[kMenuSaveGameTile] ? kMenuSaveGameTile : kMenuBlankTitleTile;
        case kMenuLoadGame: return kMenuNewGameTile + 1;
        case kMenuTraining: return kMenuNewGameTile + 2;
#endif
        case kMenuOptions:  return waloff[kMenuOptionsTile] ? kMenuOptionsTile : kMenuBlankTitleTile;
        case kMenuQuitGame: return kMenuNewGameTile + 4;
        default:            return kMenuNewGameTile + nItem;
    }
}

// Lettering available for composing menu titles, cut from the stock menu tiles:
// 3460 NEW GAME, 3461 LOAD GAME, 3463 VOLUME, 3464 QUIT GAME, 3465 MUSIC, 3467 PLAYER.
struct MenuGlyph { char c; int16_t tile, x0, x1; };

static const MenuGlyph kMenuGlyphs[] = {
    { 'A', 3460, 86, 99 },  { 'C', 3465, 95, 107 }, { 'D', 3461, 64, 76 }, { 'E', 3460, 115, 126 },
    { 'G', 3460, 73, 84 },  { 'I', 3465, 90, 93 },  { 'L', 3461, 22, 31 }, { 'M', 3460, 101, 113 },
    { 'N', 3460, 31, 41 },  { 'O', 3461, 33, 47 },  { 'P', 3467, 42, 51 }, { 'R', 3467, 102, 112 },
    { 'S', 3465, 78, 88 },  { 'T', 3464, 62, 72 },  { 'U', 3465, 64, 76 }, { 'V', 3463, 39, 49 },
    { 'Y', 3467, 76, 88 },
};

static const int kMenuGlyphTiles[] = { 3460, 3461, 3463, 3464, 3465, 3467, kMenuBlankTitleTile };

// palette indices belonging to the lettering (fill, outline, shadow)
static const uint8_t kMenuTextIdx[] = { 11, 19, 20, 21, 30, 38, 43, 44, 47, 65, 68, 71, 76, 78, 79, 81, 83, 84, 85,
                                        171, 172, 173, 185, 186, 187, 188, 189, 224, 238, 239, 243 };

static int menu_FindGlyph(char c)
{
    for (int i = 0; i < (int)ARRAY_SIZE(kMenuGlyphs); i++)
        if (kMenuGlyphs[i].c == c)
            return i;
    return -1;
}

// Builds a main-menu style item tile (the NEW GAME frame with new lettering).
static bool menu_BuildItemTile(int nTile, const char *text)
{
    if (waloff[nTile])
        return true;

    static const int kGlyphGap = 2, kSpace = 7;
    static const int kInteriorX0 = 5, kInteriorX1 = 151, kInteriorY0 = 3, kInteriorY1 = 16;
    static const int kWoodShift = 26;
    bool isText[256] = {};
    for (uint8_t i : kMenuTextIdx)
        isText[i] = true;

    for (int t : kMenuGlyphTiles)
    {
        tileLoad(t);
        if (!waloff[t])
            return false;
    }

    if (tilesiz[kMenuNewGameTile].x != 157 || tilesiz[kMenuNewGameTile].y != 20 ||
        tilesiz[kMenuBlankTitleTile].x != 209 || tilesiz[kMenuBlankTitleTile].y != 21)
        return false;

    int total = -kGlyphGap;
    for (const char *p = text; *p; p++)
    {
        if (*p == ' ') { total += kSpace + kGlyphGap; continue; }
        int const l = menu_FindGlyph(*p);
        if (l < 0)
            return false;
        total += kMenuGlyphs[l].x1 - kMenuGlyphs[l].x0 + 1 + kGlyphGap;
    }

    int const w = 157, h = 20;
    if (total > kInteriorX1 - kInteriorX0 + 1 || !tileCreate(nTile, w, h))
        return false;

    uint8_t *dst = (uint8_t *)waloff[nTile];
    memcpy(dst, (uint8_t *)waloff[kMenuNewGameTile], w * h);

    // clear the lettering by repainting the interior with plain wood
    uint8_t const *wood = (uint8_t const *)waloff[kMenuBlankTitleTile];
    int const woodH = tilesiz[kMenuBlankTitleTile].y;
    for (int x = kInteriorX0; x <= kInteriorX1; x++)
        for (int y = kInteriorY0; y <= kInteriorY1; y++)
            dst[x * h + y] = wood[(x + kWoodShift) * woodH + y];

    int cx = kInteriorX0 + ((kInteriorX1 - kInteriorX0 + 1) - total) / 2;
    for (const char *p = text; *p; p++)
    {
        if (*p == ' ') { cx += kSpace + kGlyphGap; continue; }

        auto const &g = kMenuGlyphs[menu_FindGlyph(*p)];
        uint8_t const *src = (uint8_t const *)waloff[g.tile];
        int const srcH = tilesiz[g.tile].y;
        for (int x = g.x0; x <= g.x1; x++)
            for (int y = kInteriorY0; y <= kInteriorY1; y++)
            {
                uint8_t const c = src[x * srcH + y];
                if (isText[c])
                    dst[(cx + x - g.x0) * h + y] = c;
            }
        cx += g.x1 - g.x0 + 1 + kGlyphGap;
    }

    tileInvalidate(nTile, -1, -1);
    return true;
}

static void menu_BuildOptionsTile()
{
    menu_BuildItemTile(kMenuOptionsTile, "OPTIONS");
#ifdef PCEXHUMED_GAMESTATION_GO
    menu_BuildItemTile(kMenuSaveGameTile, "SAVE GAME");
#endif
}


void ClearCinemaSeen()
{
    memset(nCinemaSeen, 0, sizeof(nCinemaSeen));
}

unsigned int menu_RandomBit2()
{
    unsigned int result = nRandom & 1;

    if ( --dword_9AB57 > 0 )
    {
        nRandom = (result << 31) | (nRandom >> 1);
    }
    else
    {
        dword_9AB57 = 31;
        nRandom ^= nRandom >> 4;
    }
    return result;
}

int menu_RandomLong2()
{
    int randLong = 0;

    for (int i = 0; i < 32; i++)
    {
        int val = menu_RandomBit2();
        randLong *= 2;
        randLong |= val;
    }

    return randLong;
}

void InitEnergyTile()
{
    memset(energytile, 96, sizeof(energytile));
    for (int i = 0; i < 16; i++)
    {
        int nTile = kClockSymbol1 + i;
        if (waloff[nTile] == 0) tileLoad(nTile);
    }
}

void DoEnergyTile()
{
    if (!waloff[kEnergy1]) tileLoad(kEnergy1);
    if (!waloff[kEnergy2]) tileLoad(kEnergy2);

    nButtonColor += nButtonColor < 0 ? 8 : 0;

    uint8_t *ptr1 = (uint8_t*)(waloff[kEnergy1] + 1984);
    uint8_t *ptr2 = (uint8_t*)(waloff[kEnergy1] + 2048);

    short nColor = nButtonColor + 161;

    int i, j;

    for (i = 0; i < 32; i++)
    {
        memset(ptr1, nColor, 64);
        memset(ptr2, nColor, 64);

        ptr1 -= 64;
        ptr2 += 64;

        nColor++;

        if (nColor >= 168) {
            nColor = 160;
        }
    }

    tileInvalidate(kEnergy1, -1, -1);

    if (nSmokeSparks)
    {
        uint8_t *c = &energytile[67]; // skip a line
        uint8_t *ptrW = (uint8_t*)waloff[kEnergy2];

        for (i = 0; i < 64; i++)
        {
            for (j = 0; j < 64; j++)
            {
                uint8_t val = *c;

                if (val != 96)
                {
                    if (val > 158) {
                        *ptrW = val - 1;
                    }
                    else {
                        *ptrW = 96;
                    }
                }
                else
                {
                    if (menu_RandomBit2()) {
                        *ptrW = *c;
                    }
                    else
                    {
                        uint8_t al = *(c + 1);
                        uint8_t ah = *(c - 1);

                        if (al <= ah) {
                            al = ah;
                        }

                        uint8_t cl = al;

                        al = *(c - 66);
                        if (cl <= al) {
                            cl = al;
                        }

                        al = *(c + 66);
                        if (cl <= al) {
                            cl = al;
                        }

                        al = *(c + 66);
                        if (cl <= al) {
                            cl = al;
                        }

                        al = *(c + 66);
                        if (cl <= al) {
                            cl = al;
                        }

                        al = *(c - 65);
                        if (cl <= al) {
                            cl = al;
                        }

                        al = *(c - 67);
                        if (cl > al) {
                            al = cl;
                        }

                        cl = al;

                        if (al <= 159) {
                            *ptrW = 96;
                        }
                        else
                        {
                            if (!menu_RandomBit2()) {
                                cl--;
                            }

                            *ptrW = cl;
                        }
                    }     
                }

                c++;
                ptrW++;
            }

            c += 2;
        }

        c = &energytile[67];
        ptrW = (uint8_t*)waloff[kEnergy2];

        // copy back to energytile[]
        for (i = 0; i < 64; i++)
        {
            memcpy(c, ptrW, 64);
            c += 66;
            ptrW += 64;
        }

        ptrW = (uint8_t*)waloff[kEnergy2];

        // kEnergy2 is 64 x 64
        for (i = 0; i < 4096; i++)
        {
            if (ptrW[i] == 96) {
                ptrW[i] = 255; // -1?
            }
        }

        word_9AB5B--;
        if (word_9AB5B <= 0)
        {
            int randSize  = (RandomSize(5) & 0x1F) + 16;
            int randSize2 = (RandomSize(5) & 0x1F) + 16;

            int val = randSize << 5;
            val += randSize;
            val *= 2;
            val += randSize2;

            assert(val < 4356);

            energytile[val] = 175;
            word_9AB5B = 1;
        }
        tileInvalidate(kEnergy2, -1, -1);
    }
}

int nPlasmaTile = kTile4092;
int nLogoTile;

#define kPlasmaWidth	320
#define kPlasmaHeight	80

void menu_DoPlasma()
{
    if (!nLogoTile)
        nLogoTile = EXHUMED ? kExhumedLogo : kPowerslaveLogo;
    if (waloff[kTile4092] == 0)
    {
        tileCreate(kTile4092, kPlasmaWidth, kPlasmaHeight);

        memset((void*)waloff[kTile4092], 96, kPlasmaWidth*kPlasmaHeight);

        waloff[kTile4093] = (intptr_t)plasmaBuffer;
        memset(plasmaBuffer, 96, sizeof(plasmaBuffer));

        nSmokeLeft = 160 - tilesiz[nLogoTile].x / 2;
        nSmokeRight = nSmokeLeft + tilesiz[nLogoTile].x;

        tilesiz[kTile4093].x = kPlasmaWidth;
        tilesiz[kTile4093].y = kPlasmaHeight;

        nSmokeTop    = 40 - tilesiz[nLogoTile].y / 2;
        nSmokeBottom = nSmokeTop + tilesiz[nLogoTile].y - 1;

        //uint32_t t = time(0) << 16;
        //uint32_t t2 = time(0) | t;
        nRandom = timerGetPerformanceCounter();

        for (int i = 0; i < 5; i++)
        {
            int logoWidth = tilesiz[nLogoTile].x;
#if 1
            plasma_C[i] = (nSmokeLeft + wrand() % logoWidth) << 16;
            plasma_B[i] = (menu_RandomLong2() % 327680) + 0x10000;
#else
            int r = wrand();
            int rand2 = menu_RandomLong2();

            __asm {
                mov		ebx, i
                mov		ecx, logoWidth
                mov     eax, r
                mov		edx, eax
                sar     edx, 31
                idiv    ecx

                add     edx, nSmokeLeft
                shl     edx, 16
                mov     ecx, 327680
                mov     plasma_C[ebx * 4], edx
                xor     edx, edx
                mov		eax, rand2
//				call    menu_RandomLong2
                div     ecx
                add     edx, 10000h
                mov     plasma_B[ebx * 4], edx
            };
#endif

            if (menu_RandomBit2()) {
                plasma_B[i] = -plasma_B[i];
            }

            plasma_A[i] = menu_RandomBit2();
        }
    }

    videoClearScreen(overscanindex);

    uint8_t *r_ebx = (uint8_t*)waloff[nPlasmaTile] + 81;
    uint8_t *r_edx = (uint8_t*)waloff[nPlasmaTile ^ 1] + 81; // flip between value of 4092 and 4093 with xor

    for (int x = 0; x < kPlasmaWidth - 2; x++)
//	for (int x = 1; x < 318; x++)
    {
//		for (int y = 1; y < 79; y++)
        for (int y = 0; y < kPlasmaHeight - 2; y++)
        {
            uint8_t al = *r_edx;

            if (al != 96)
            {
                if (al > 158) {
                    *r_ebx = al - 1;
                }
                else {
                    *r_ebx = 96;
                }
            }
            else
            {
                if (menu_RandomBit2()) {
                    *r_ebx = *r_edx;
                }
                else
                {
                    uint8_t al = *(r_edx + 1);
                    uint8_t cl = *(r_edx - 1);

                    if (al <= cl) {
                        al = cl;
                    }

                    cl = al;
                    al = *(r_edx - 80);
                    if (cl <= al) {
                        cl = al;
                    }

                    al = *(r_edx + 80);
                    if (cl <= al) {
                        cl = al;
                    }

                    al = *(r_edx + 80);
                    if (cl <= al) {
                        cl = al;
                    }

                    al = *(r_edx + 80);
                    if (cl <= al) {
                        cl = al;
                    }

                    al = *(r_edx - 79);
                    if (cl > al) {
                        al = cl;
                    }

                    cl = *(r_edx - 81);
                    if (al <= cl) {
                        al = cl;
                    }

                    cl = al;

                    if (al <= 159) {
                        *r_ebx = 96;
                    }
                    else
                    {
                        if (!menu_RandomBit2()) {
                            cl--;
                        }

                        *r_ebx = cl;
                    }
                }
            }

            // before restarting inner loop
            r_edx++;
            r_ebx++;
        }

        // before restarting outer loop
        r_edx += 2;
        r_ebx += 2;
    }

    if (!waloff[nLogoTile]) tileLoad(nLogoTile);

    for (int j = 0; j < 5; j++)
    {
        int pB = plasma_B[j];
        int pC = plasma_C[j];
        int badOffset =  (pC>>16) < nSmokeLeft || (pC>>16) >= nSmokeRight;

        uint8_t *ptr3 = (uint8_t*)(waloff[nLogoTile] + ((pC >> 16) - nSmokeLeft) * tilesiz[nLogoTile].y);

        plasma_C[j] += plasma_B[j];

        if ((pB > 0 && (plasma_C[j] >> 16) >= nSmokeRight) || (pB < 0 && (plasma_C[j] >> 16) <= nSmokeLeft))
        {
            int esi = plasma_A[j];
            plasma_B[j] = -plasma_B[j];
            plasma_A[j] = esi == 0;
        }

        if (badOffset)
            continue;

        unsigned int nSmokeOffset = 0;

        if (plasma_A[j])
        {
            nSmokeOffset = nSmokeTop;

            while (nSmokeOffset < nSmokeBottom)
            {
                uint8_t al = *ptr3;
                if (al != 255 && al != 96) {
                    break;
                }

                nSmokeOffset++;
                ptr3++;
            }
        }
        else
        {
            nSmokeOffset = nSmokeBottom;

            ptr3 += tilesiz[nLogoTile].y - 1;

            while (nSmokeOffset > nSmokeTop)
            {
                uint8_t al = *ptr3;
                if (al != 255 && al != 96) {
                    break;
                }

                nSmokeOffset--;
                ptr3--;
            }
        }

        uint8_t *v28 = (uint8_t*)(80 * (plasma_C[j] >> 16) + waloff[nPlasmaTile]);
        v28[nSmokeOffset] = 175;
    }

    tileInvalidate(nPlasmaTile,-1,-1);

    overwritesprite(0,   0,  nPlasmaTile,  0, 2, kPalNormal);
    overwritesprite(160, 40, nLogoTile, 0, 3, kPalNormal);

    // flip between tile 4092 and 4093
    if (nPlasmaTile == kTile4092) {
        nPlasmaTile = kTile4093;
    }
    else if (nPlasmaTile == kTile4093) {
        nPlasmaTile = kTile4092;
    }

    // draw the fire urn/lamp thingies
    int dword_9AB5F = ((int)totalclock/16) & 3;

    overwritesprite(50,  150, kTile3512 + dword_9AB5F, 0, 3, kPalNormal);
    overwritesprite(270, 150, kTile3512 + ((dword_9AB5F + 2) & 3), 0, 3, kPalNormal);

    // TEMP
    int time = (int)totalclock + 4;
    while ((int)totalclock < time) {
        HandleAsync();
    }
}


int8_t MapLevelOffsets[] = { 0, 50, 10, 20, 0, 45, -20, 20, 5, 0, -10, 10, 30, -20, 0, 20, 0, 0, 0, 0 };

struct TILEFRAMEDEF
{
    short nTile;
    short xOffs;
    short yOffs;
};

// 22 bytes
struct MapNamePlaque
{
    short xPos;
    short yPos;
    TILEFRAMEDEF tiles[2];
    TILEFRAMEDEF text;
};

MapNamePlaque mapNamePlaques[] = {
    { 100, 170, {{kTile3376, 0, 0}, {kTile3377, 0, 0}}, {kTile3411, 18, 6} },
    { 230, 10,  {{kTile3378, 0, 0}, {kTile3379, 0, 0}}, {kTile3414, 18, 6} }, // DENDUR (level 2)
    { 180, 125, {{kTile3380, 0, 0}, {kTile3381, 0, 0}}, {kTile3417, 18, 6} }, // Kalabash
    { 10,  95,  {{kTile3382, 0, 0}, {kTile3383, 0, 0}}, {kTile3420, 18, 6} },
    { 210, 160, {{kTile3384, 0, 0}, {kTile3385, 0, 0}}, {kTile3423, 18, 6} },
    { 10,  110, {{kTile3371, 0, 0}, {kTile3386, 0, 0}}, {kTile3426, 18, 6} },
    { 10,  50,  {{kTile3387, 0, 0}, {kTile3388, 0, 0}}, {kTile3429, 18, 6} },
    { 140, 0,   {{kTile3389, 0, 0}, {kTile3390, 0, 0}}, {kTile3432, 18, 6} },
    { 30,  20,  {{kTile3391, 0, 0}, {kTile3392, 0, 0}}, {kTile3435, 18, 6} },
    { 200, 150, {{kTile3409, 0, 0}, {kTile3410, 0, 0}}, {kTile3418, 20, 4} },
    { 145, 170, {{kTile3393, 0, 0}, {kTile3394, 0, 0}}, {kTile3438, 18, 6} },
    { 80,  80,  {{kTile3395, 0, 0}, {kTile3396, 0, 0}}, {kTile3441, 18, 6} },
    { 15,  0,   {{kTile3397, 0, 0}, {kTile3398, 0, 0}}, {kTile3444, 18, 5} },
    { 220, 35,  {{kTile3399, 0, 0}, {kTile3400, 0, 0}}, {kTile3447, 18, 6} },
    { 190, 40,  {{kTile3401, 0, 0}, {kTile3402, 0, 0}}, {kTile3450, 18, 6} },
    { 20,  130, {{kTile3403, 0, 0}, {kTile3404, 0, 0}}, {kTile3453, 19, 6} },
    { 220, 160, {{kTile3405, 0, 0}, {kTile3406, 0, 0}}, {kTile3456, 18, 6} },
    { 20,  10,  {{kTile3407, 0, 0}, {kTile3408, 0, 0}}, {kTile3459, 18, 6} },
    { 200, 10,  {{kTile3412, 0, 0}, {kTile3413, 0, 0}}, {kTile3419, 18, 5} },
    { 20,  10,  {{kTile3415, 0, 0}, {kTile3416, 0, 0}}, {kTile3421, 19, 4} }
};

// 3 different types of fire, each with 4 frames
TILEFRAMEDEF FireTiles[3][4] = {
    {{ kTile3484,0,3 },{ kTile3485,0,0 },{ kTile3486,0,3 },{ kTile3487,0,0 }},
    {{ kTile3488,1,0 },{ kTile3489,1,0 },{ kTile3490,0,1 },{ kTile3491,1,1 }},
    {{ kTile3492,1,2 },{ kTile3493,1,0 },{ kTile3494,1,2 },{ kTile3495,1,0 }}
};

struct Fire
{
    short nFireType;
    short xPos;
    short yPos;
};

// 20 bytes
struct MapFire
{
    short nFires;
    Fire fires[3];
};

/*
 level 1 - 3 fires
 level 2 - 3 fires
 level 3 - 1 fire

*/

MapFire MapLevelFires[] = {
    {3, {{0, 107, 95}, {1, 58,  140}, {2, 28,   38}}},
    {3, {{2, 240,  0}, {0, 237,  32}, {1, 200,  30}}},
    {2, {{2, 250, 57}, {0, 250,  43}, {2, 200,  70}}},
    {2, {{1, 82,  59}, {2, 84,   16}, {0, 10,   95}}},
    {2, {{2, 237, 50}, {1, 215,  42}, {1, 210,  50}}},
    {3, {{0, 40,   7}, {1, 75,    6}, {2, 100,  10}}},
    {3, {{0, 58,  61}, {1, 85,   80}, {2, 111,  63}}},
    {3, {{0, 260, 65}, {1, 228,   0}, {2, 259,  15}}},
    {2, {{0, 81,  38}, {2, 58,   38}, {2, 30,   20}}},
    {3, {{0, 259, 49}, {1, 248,  76}, {2, 290,  65}}},
    {3, {{2, 227, 66}, {0, 224,  98}, {1, 277,  30}}},
    {2, {{0, 100, 10}, {2, 48,   76}, {2, 80,   80}}},
    {3, {{0, 17,   2}, {1, 29,   49}, {2, 53,   28}}},
    {3, {{0, 266, 42}, {1, 283,  99}, {2, 243, 108}}},
    {2, {{0, 238, 19}, {2, 240,  92}, {2, 190,  40}}},
    {2, {{0, 27,   0}, {1, 70,   40}, {0, 20,  130}}},
    {3, {{0, 275, 65}, {1, 235,   8}, {2, 274,   6}}},
    {3, {{0, 75,  45}, {1, 152, 105}, {2, 24,   68}}},
    {3, {{0, 290, 25}, {1, 225,  63}, {2, 260, 110}}},
    {0, {{1, 20,  10}, {1, 20,   10}, {1, 20,   10}}}
};

int menu_DrawTheMap(int nLevel, int nLevelNew, int nLevelBest)
{
    int i;
    int x = 0;
    int var_2C = 0;
    int nIdleSeconds = 0;
    int bFadeDone = kFalse;

    int startTime = (int)totalclock;

    ClearAllKeys();
    UnMaskStatus();
    videoSetViewableArea(0, 0, xdim - 1, ydim - 1);

    // 0-offset the level numbers
    nLevel--;
    nLevelNew--;
    nLevelBest--;

    if (nLevel >= kMap20) { // max single player levels
        return -1;
    }

    if (nLevelNew >= kMap20) {
        return -1;
    }

    if (nLevel < 0) {
        nLevel = 0;
    }

    if (nLevelNew < 0) {
        nLevelNew = nLevel;
    }

    int curYPos = MapLevelOffsets[nLevel] + (200 * (nLevel / 2));
    int destYPos = MapLevelOffsets[nLevelNew] + (200 * (nLevelNew / 2));

    if (curYPos < destYPos) {
        var_2C = 2;
    }

    if (curYPos > destYPos) {
        var_2C = -2;
    }

    int runtimer = (int)totalclock;

    // Trim smoke in widescreen
    vec2_t mapwinxy1 = windowxy1, mapwinxy2 = windowxy2;
    int32_t width = mapwinxy2.x - mapwinxy1.x + 1, height = mapwinxy2.y - mapwinxy1.y + 1;
    if (3 * width > 4 * height)
    {
        mapwinxy1.x += (width - 4 * height / 3) / 2;
        mapwinxy2.x -= (width - 4 * height / 3) / 2;
    }

    // User has 12 seconds to do something on the map screen before loading the current level
    while (nIdleSeconds < 12)
    {
        HandleAsync();

        videoClearScreen(overscanindex); // fix hall of mirrors when console renders offscreen in widescreen resolutions.

        if (((int)totalclock - startTime) / kTimerTicks)
        {
            nIdleSeconds++;
            startTime = (int)totalclock;
        }

        int tileY = curYPos;

        // Draw the background screens
        for (i = 0; i < 10; i++)
        {
            overwritesprite(x, tileY, kTile3353 + i, 0, 2, kPalNormal);
            tileY -= 200;
        }

        // for each level - drawing the 'level completed' on-fire smoke markers
        for (i = 0; i < kMap20; i++)
        {
            int screenY = (i >> 1) * -200;

            if (nLevelBest >= i) // check if the player has finished this level
            {
                for (int j = 0; j < MapLevelFires[i].nFires; j++)
                {
                    int nFireFrame = (((int)totalclock >> 4) & 3);
                    assert(nFireFrame >= 0 && nFireFrame < 4);

                    int nFireType = MapLevelFires[i].fires[j].nFireType;
                    assert(nFireType >= 0 && nFireType < 3);

                    int nTile = FireTiles[nFireType][nFireFrame].nTile;
                    int smokeX = MapLevelFires[i].fires[j].xPos + FireTiles[nFireType][nFireFrame].xOffs;
                    int smokeY = MapLevelFires[i].fires[j].yPos + FireTiles[nFireType][nFireFrame].yOffs + curYPos + screenY;

                    // Use rotatesprite to trim smoke in widescreen
                    rotatesprite(smokeX << 16, smokeY << 16, 65536L, 0,
                                 nTile, 0, kPalNormal, 16 + 2, mapwinxy1.x, mapwinxy1.y, mapwinxy2.x, mapwinxy2.y);
//                    overwritesprite(smokeX, smokeY, nTile, 0, 2, kPalNormal);
                }
            }

            int t = ((((int)totalclock & 16) >> 4));

            int nTile = mapNamePlaques[i].tiles[t].nTile;

            int nameX = mapNamePlaques[i].xPos + mapNamePlaques[i].tiles[t].xOffs;
            int nameY = mapNamePlaques[i].yPos + mapNamePlaques[i].tiles[t].yOffs + curYPos + screenY;

            // Draw level name plaque
            overwritesprite(nameX, nameY, nTile, 0, 2, kPalNormal);

            int8_t shade = 96;

            if (nLevelNew == i)
            {
                shade = (Sin(16 * (int)totalclock) + 31) >> 8;
            }
            else if (nLevelBest >= i)
            {
                shade = 31;
            }

            int textY = mapNamePlaques[i].yPos + mapNamePlaques[i].text.yOffs + curYPos + screenY;
            int textX = mapNamePlaques[i].xPos + mapNamePlaques[i].text.xOffs;
            nTile = mapNamePlaques[i].text.nTile;

            // draw the text, alternating between red and black
            overwritesprite(textX, textY, nTile, shade, 2, kPalNormal);
        }

        videoNextPage();
        if (!bFadeDone)
        {
            bFadeDone = kTrue;
            FadeIn();
        }

        if (curYPos == destYPos)
        {
            if (KB_KeyDown[sc_UpArrow])
            {
                KB_KeyDown[sc_UpArrow] = 0;

                if (nLevelNew <= nLevelBest)
                {
                    nLevelNew++;
                    assert(nLevelNew < 20);

                    destYPos = MapLevelOffsets[nLevelNew] + (200 * (nLevelNew / 2));

                    if (curYPos <= destYPos) {
                        var_2C = 2;
                    }
                    else {
                        var_2C = -2;
                    }

                    nIdleSeconds = 0;
                }
            }

            if (KB_KeyDown[sc_DownArrow])
            {
                KB_KeyDown[sc_DownArrow] = 0;

                if (nLevelNew > 0)
                {
                    nLevelNew--;
                    assert(nLevelNew >= 0);

                    destYPos = MapLevelOffsets[nLevelNew] + (200 * (nLevelNew / 2));

                    if (curYPos <= destYPos) {
                        var_2C = 2;
                    }
                    else {
                        var_2C = -2;
                    }

                    nIdleSeconds = 0;
                }
            }

            if (KB_KeyDown[sc_Escape] || KB_KeyDown[sc_Space] || KB_KeyDown[sc_Return])
            {
                KB_KeyDown[sc_Escape] = 0;
                KB_KeyDown[sc_Return] = 0;
                KB_KeyDown[sc_Space] = 0;
                return nLevelNew + 1;
            }
        }
        else
        {
            // scroll the map every couple of ms
            if (totalclock - runtimer >= (kTimerTicks / 32)) {
                curYPos += var_2C;
                runtimer = (int)totalclock;
            }

            if (KB_KeyDown[sc_Escape] || KB_KeyDown[sc_Space] || KB_KeyDown[sc_Return])
            {
                if (var_2C < 8) {
                    var_2C *= 2;
                }

                KB_KeyDown[sc_Escape] = 0;
                KB_KeyDown[sc_Return] = 0;
                KB_KeyDown[sc_Space] = 0;
            }

            if (curYPos > destYPos&& var_2C > 0) {
                curYPos = destYPos;
            }

            if (curYPos < destYPos && var_2C < 0) {
                curYPos = destYPos;
            }

            nIdleSeconds = 0;
        }
    }

    MySetView(nViewLeft, nViewTop, nViewRight, nViewBottom);
    return nLevelNew + 1;
}

void menu_AdjustVolume()
{
    int nOption = 1;
    int var_8 = 0;

    while (1)
    {
        HandleAsync();

        menu_DoPlasma();

        overwritesprite(80, 50, kMenuMusicTile, (Sin((int)totalclock << 4) >> 9) * (nOption == 0), 2, kPalNormal);
        overwritesprite(55, 75, kMenuBlankTitleTile, 0, 2, kPalNormal);

        seq_DrawGunSequence(
            SeqOffsets[kSeqSlider], // eax
            MusicVolume % 3, // pick one of 3 frames?
            (MusicVolume >> 1) - 93, // ebx. must be x???
            -22,
            0,
            0);

        overwritesprite(80, 110, kMenuSoundFxTile, (Sin((int)totalclock << 4) >> 9) * (nOption == 1), 2, kPalNormal);
        overwritesprite(55, 135, kMenuBlankTitleTile, 0, 2, kPalNormal);

        seq_DrawGunSequence(
            SeqOffsets[kSeqSlider],
            FXVolume % 3,
            (FXVolume / 2) - 93,
            38,
            0,
            0);

        int y = (60 * nOption) + 38;

        overwritesprite(60,  y, kMenuCursorTile, 0, 2, kPalNormal);
        overwritesprite(206, y, kMenuCursorTile, 0, 10, kPalNormal);

        videoNextPage();

        if (KB_KeyDown[sc_Escape] || KB_KeyDown[sc_Return] || KB_KeyDown[sc_Space])
        {
            PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
            KB_KeyDown[sc_Escape] = 0;
            KB_KeyDown[sc_Space]  = 0;
            KB_KeyDown[sc_Return] = 0;
            return;
        }

        if (KB_KeyDown[sc_UpArrow])
        {
            if (nOption > 0)
            {
                nOption--;
                PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            }

            KB_KeyDown[sc_UpArrow] = 0;
        }

        if (KB_KeyDown[sc_DownArrow])
        {
            if (nOption < 1)
            {
                nOption++;
                PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            }

            KB_KeyDown[sc_DownArrow] = 0;
        }

        if ((int)totalclock <= var_8) {
            continue;
        }

        var_8 = (int)totalclock + 5;

        if (KB_KeyDown[sc_LeftArrow])
        {
            switch (nOption)
            {
                case 0:
                {
                    if (MusicVolume > 3) {
                        MusicVolume -= 4;
                    }

// TODO				SetMusicVolume();
    				setCDaudiovolume(MusicVolume);
                    continue;
                }

                case 1:
                {
                    if (FXVolume > 3) {
                        FXVolume -= 4;
                    }

                    SetMasterFXVolume(FXVolume);

                    if (LocalSoundPlaying()) {
                        UpdateLocalSound();
                    }
                    else {
                        PlayLocalSound(StaticSound[kSoundAmbientStone], 0);
                    }
                    continue;
                }
            }
        }

        if (KB_KeyDown[sc_RightArrow])
        {
            switch (nOption)
            {
                case 0:
                {
                    if (MusicVolume < 252) {
                        MusicVolume += 4;
                    }

//  				SetMusicVolume();
    				setCDaudiovolume(MusicVolume);
                    continue;
                }

                case 1:
                {
                    if (FXVolume < 252) {
                        FXVolume += 4;
                    }

                    SetMasterFXVolume(FXVolume);

                    if (LocalSoundPlaying()) {
                        UpdateLocalSound();
                    }
                    else {
                        PlayLocalSound(StaticSound[kSoundAmbientStone], 0);
                    }
                    continue;
                }
            }
        }

        if (GetLocalSound() != 23) {
            continue;
        }
        else {
            StopLocalSound();
        }
    }
}

#ifdef PCEXHUMED_GAMESTATION_GO

// Mid-level position kept per save slot in a sidecar file next to the
// original save, so loading a save made during a level puts the player back
// where they were. The original slot format is left untouched.
#define kSavePosFileName "savgamea.pos"
#define kSavePosMagic    0x31534F50

struct SavePosEntry
{
    int32_t magic;
    int32_t level;
    int32_t x, y, z;
    int32_t sect;
    int32_t ang;
    int32_t horiz;
    int32_t health;
};

static bool bSaveMidLevel = false;
static bool bPendingPos = false;
static bool bPendingState = false;
static int nPendingSlot = -1;
static SavePosEntry sPendingPos;

static void menu_StatePath(int nSlot, char *pBuf, size_t nSize)
{
    Bsnprintf(pBuf, nSize, "savgamea.st%d", nSlot);
}

static void menu_StateDelete(int nSlot)
{
    char path[32];
    menu_StatePath(nSlot, path, sizeof(path));
    remove(path);
}

static void menu_SavePosWrite(int nSlot, const SavePosEntry *pEntry)
{
    SavePosEntry entry;
    memset(&entry, 0, sizeof(entry));
    if (pEntry) {
        entry = *pEntry;
    }

    FILE *fp = fopen(kSavePosFileName, "rb+");
    if (fp == NULL) {
        fp = fopen(kSavePosFileName, "wb+");
    }
    if (fp == NULL) {
        return;
    }

    fseek(fp, sizeof(entry) * nSlot, SEEK_SET);
    fwrite(&entry, sizeof(entry), 1, fp);
    fclose(fp);
}

static void menu_SavePosClear(int nSlot)
{
    if (nSlot >= 0)
    {
        menu_SavePosWrite(nSlot, NULL);
        menu_StateDelete(nSlot);
    }
    if (nPendingSlot == nSlot || nSlot < 0)
    {
        bPendingPos = false;
        bPendingState = false;
    }
}

static void menu_SavePosRead(int nSlot)
{
    bPendingPos = false;
    bPendingState = false;
    nPendingSlot = nSlot;

    char path[32];
    menu_StatePath(nSlot, path, sizeof(path));
    int nStateLevel = -1;
    if (LoadSave::CheckSave(path, &nStateLevel) && nStateLevel == GameStats.nMap) {
        bPendingState = true;
    }

    FILE *fp = fopen(kSavePosFileName, "rb");
    if (fp == NULL) {
        return;
    }

    fseek(fp, sizeof(SavePosEntry) * nSlot, SEEK_SET);
    if (fread(&sPendingPos, sizeof(sPendingPos), 1, fp) == 1 && sPendingPos.magic == kSavePosMagic) {
        bPendingPos = true;
    }
    fclose(fp);
}

static void menu_SavePosCapture(SavePosEntry *pEntry)
{
    memset(pEntry, 0, sizeof(*pEntry));

    int nSprite = PlayerList[nLocalPlayer].nSprite;
    if (nSprite < 0 || nSprite >= kMaxSprites || nNetPlayerCount || nTotalPlayers > 1) {
        return;
    }

    pEntry->magic  = kSavePosMagic;
    pEntry->level  = levelnum;
    pEntry->x      = sprite[nSprite].x;
    pEntry->y      = sprite[nSprite].y;
    pEntry->z      = sprite[nSprite].z;
    pEntry->sect   = sprite[nSprite].sectnum;
    pEntry->ang    = fix16_to_int(PlayerList[nLocalPlayer].q16angle) & kAngleMask;
    pEntry->horiz  = nVertPan[nLocalPlayer];
    pEntry->health = PlayerList[nLocalPlayer].nHealth;
}

// Called once the loaded level has been built and the player (re)spawned.
void menu_ApplyLoadedPosition()
{
    if (!bPendingPos) {
        return;
    }
    bPendingPos = false;

    const SavePosEntry &e = sPendingPos;
    int nPlayer = nLocalPlayer;
    int nSprite = PlayerList[nPlayer].nSprite;
    int nDopple = nDoppleSprite[nPlayer];

    if (nNetPlayerCount || nTotalPlayers > 1 || e.level != levelnum || nSprite < 0 || nDopple < 0) {
        return;
    }
    if (e.sect < 0 || e.sect >= numsectors || !inside(e.x, e.y, (int16_t)e.sect)) {
        return;
    }

    int nZ = e.z;
    if (nZ > sector[e.sect].floorz)   nZ = sector[e.sect].floorz;
    if (nZ < sector[e.sect].ceilingz) nZ = sector[e.sect].ceilingz;

    mychangespritesect(nSprite, e.sect);
    mychangespritesect(nDopple, e.sect);

    sprite[nSprite].x = sprite[nDopple].x = e.x;
    sprite[nSprite].y = sprite[nDopple].y = e.y;
    sprite[nSprite].z = sprite[nDopple].z = nZ;
    sprite[nSprite].zvel = 0;

    Player *pPlayer = &PlayerList[nPlayer];
    pPlayer->q16angle = pPlayer->q16oangle = fix16_from_int(e.ang & kAngleMask);
    sprite[nSprite].ang = sprite[nDopple].ang = e.ang & kAngleMask;
    pPlayer->opos = sprite[nSprite].xyz;

    pPlayer->q16ohoriz = pPlayer->q16horiz = nVertPan[nPlayer] = nDestVertPan[nPlayer] = e.horiz;
    nPlayerViewSect[nPlayer] = e.sect;

    if (e.health > 0) {
        pPlayer->nHealth = e.health;
    }
}

// Restores the complete level state saved with the slot (enemies, pickups,
// doors, switches, ...). Returns false, leaving the freshly built level
// untouched, if there is none; the saved position is applied instead.
bool menu_ApplyLoadedState()
{
    if (bPendingState && !nNetPlayerCount && nTotalPlayers <= 1 && nPendingSlot >= 0)
    {
        bPendingState = false;
        bPendingPos = false;

        char path[32];
        menu_StatePath(nPendingSlot, path, sizeof(path));
        if (LoadSave::LoadGame(path)) {
            return true;
        }
    }

    bPendingState = false;
    menu_ApplyLoadedPosition();
    return false;
}

#endif

int menu_NewGameMenu()
{
    const char endMark = 0xF;
    char nameList[kMaxSaveSlots][kMaxSaveSlotChars];
    int nameListSize = sizeof(nameList);

    int nNameOffset = 0; // char index into slot name string
    int nSlot = 0;

    int arg_3E = tilesiz[kMenuBlankTitleTile].x - 10;

    FILE *fp = fopen(kSaveFileName, "rb");
    if (fp == NULL)
    {
        memset(nameList,   0, nameListSize);
        memset(&GameStats, 0, sizeof(GameStat));

        fp = fopen(kSaveFileName, "wb+");
        if (fp != NULL)
        {
            // write new blank save file
            fwrite(nameList, nameListSize, 1, fp);
            for (int i = 0; i < kMaxSaveSlots; i++) {
                fwrite(&GameStats, sizeof(GameStats), 1, fp);
            }

            fwrite(&endMark, sizeof(endMark), 1, fp);
            fclose(fp);
        }
    }
    else
    {
        int nRead = fread(nameList, 1, nameListSize, fp);
        if (nRead != nameListSize)
        {
            memset(nameList, 0, nameListSize);
        }

        fclose(fp);
    }

    //	while (1)
    {
        ClearAllKeys();

        while (1)
        {
            HandleAsync();
            menu_DoPlasma();

            int y = (tilesiz[kMenuBlankTitleTile].y - (tilesiz[kMenuBlankTitleTile].y / 2) / 2) + 65;
            rotatesprite(160 << 16, y << 16, 0x10000, 0, kMenuNewGameTile, 0, 0, 2, 0, 0, xdim, ydim);

            int edi = 0;

            int arg_4A = 90;
            int arg_4E = 98;

            // Loop #3
            for (int i = 0; i < 5; i++)
            {
                int8_t shade = ((Sin((int)totalclock << 4) >> 9) * (i == nSlot)) + ((i != nSlot) * 31);

                overwritesprite(55, arg_4A, kMenuBlankTitleTile, shade, 2, kPalNormal);
                myprintext(63, arg_4E, nameList[i], 0);

                arg_4E += 22;
                arg_4A += 22;

                edi++;
            }

            edi = nSlot * 22;

            // draw selection markers
            overwritesprite(35, edi + 78, kMenuCursorTile, 0, 2, kPalNormal);
            overwritesprite(233, edi + 78, kMenuCursorTile, 0, 10, kPalNormal);
            videoNextPage();

            //nPages--;
            //if (nPages > 0) {
            //    continue;
            //}

            if (KB_KeyDown[sc_Escape])
            {
                PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                KB_KeyDown[sc_Escape] = 0;
                return -1;
            }

            if (KB_KeyDown[sc_UpArrow])
            {
                PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
                if (nSlot <= 0) {
                    nSlot = 4;
                }
                else {
                    nSlot--;
                }

                KB_KeyDown[sc_UpArrow] = 0;
                ClearAllKeys();
                continue;
            }

            if (KB_KeyDown[sc_DownArrow])
            {
                PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
                if (nSlot >= 4) {
                    nSlot = 0;
                }
                else {
                    nSlot++;
                }

                KB_KeyDown[sc_DownArrow] = 0;
                ClearAllKeys();
                continue;
            }

            if (KB_KeyDown[sc_Return] || KB_KeyWaiting())
            {
                break;
            }
        }
    }

    PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
    if (KB_KeyDown[sc_Return]) {
        ClearAllKeys();
    }

    char *pName = nameList[nSlot];
    int nNameLength = strlen(pName);

#ifdef PCEXHUMED_GAMESTATION_GO
    // No keyboard on the GameStation: skip the name-edit loop (and the
    // keyboard-only overwrite prompt) for both fresh and occupied slots,
    // auto-naming the slot "PLAYER n" so New Game can never dead-end.
    memset(pName, 0, kMaxSaveSlotChars);
    Bsnprintf(pName, kMaxSaveSlotChars, "PLAYER %d", nSlot + 1);

    fp = fopen(kSaveFileName, "rb+");
    if (fp == NULL) {
        return -1;
    }

    memset(&GameStats, 0, sizeof(GameStat));
    GameStats.nWeapons = 1;
    GameStats.nMap = 1;

    fwrite(nameList, sizeof(nameList), 1, fp);
    fseek(fp, sizeof(nameList), SEEK_SET);
    fseek(fp, nSlot * sizeof(GameStat), SEEK_CUR);
    fwrite(&GameStats, sizeof(GameStat), 1, fp);
    fclose(fp);
    menu_SavePosClear(nSlot);
    bPendingPos = false;
    return nSlot;
#endif

    memset(pName, 0, nNameLength);

    menu_DoPlasma();
    overwritesprite(55, (nSlot * 22) + 90, kMenuBlankTitleTile, 0, 2, kPalNormal);

    int arg_5A = 90;
    int arg_52 = 98;

    for (int i = 0; i < 5; i++)
    {
        overwritesprite(55, arg_5A, kMenuBlankTitleTile, (i != nSlot) * 31, 2, kPalNormal);
        myprintext(63, arg_52, nameList[i], 0);

        arg_52 += 22;
        arg_5A += 22;
    }

    int x = 35;
    int y = (nSlot * 22) + 78;

    while (1)
    {
        HandleAsync();

        overwritesprite(x, y, kMenuCursorTile, 0, 2, kPalNormal);
        overwritesprite(233, y, kMenuCursorTile, 0, 10, kPalNormal);
        videoNextPage();

        char ch = 0;

check_keys:
        if (KB_KeyWaiting())
        {
            HandleAsync();

            ch = KB_GetCh();
            if (!ch)
            {
                KB_GetCh();
                goto check_keys;
            }

            // handle key input
            if (ch == asc_Enter)
            {
                // loc_39ACA:
                nameList[nSlot][nNameOffset] = 0;

                PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                KB_KeyDown[sc_Return] = 0;

                if (nameList[nSlot][0] == 0) {
                    return -1;
                }

                if (nNameLength) // does the save slot already exist?
                {
                    menu_DoPlasma();
                    if (Query(2, 4, "Overwrite existing game?", "Y/N", 'Y', 13, 'N', 27) >= 2) {
                        return -1;
                    }
                }

                FILE *fp = fopen(kSaveFileName, "rb+");
                if (fp == NULL) {
                    return -1;
                }

                memset(&GameStats, 0, sizeof(GameStat));
                GameStats.nWeapons = 1;
                GameStats.nMap = 1;

                fwrite(nameList, sizeof(nameList), 1, fp);
                fseek(fp, sizeof(nameList), SEEK_SET);
                fseek(fp, nSlot * sizeof(GameStat), SEEK_CUR);
                fwrite(&GameStats, sizeof(GameStat), 1, fp);
                fclose(fp);
                return nSlot;
            }
            else
            {
                // Enter wasn't pressed
                PlayLocalSound(4, 0); // ??

                if (ch == asc_BackSpace)
                {
                    nameList[nSlot][nNameOffset] = 0;

                    if (nNameOffset > 0) {
                        nNameOffset--;
                    }

                    nameList[nSlot][nNameOffset] = 0;
                }
                else if (ch == asc_Escape)
                {
                    PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                    KB_ClearKeysDown();
                    KB_FlushKeyboardQueue();
                    KB_KeyDown[sc_Escape] = 0;
                    return -1;
                }
                else
                {
                    // check if a slot name is being typed
                    if ((ch >= '0' && ch <= '9')
                    ||  (ch >= 'A' && ch <= 'Z')
                    ||  (ch >= 'a' && ch <= 'z')
                    ||  (ch == ' '))
                    {
                        ch = toupper(ch);
                        if (nNameOffset < 24) // n chars per slot name
                        {
                            nameList[nSlot][nNameOffset] = ch;
                            nNameOffset++;
                            nameList[nSlot][nNameOffset] = '\0'; // null terminate in the new offset

                            int nLen = MyGetStringWidth(nameList[nSlot]);
                            if (nLen > arg_3E)
                            {
                                nNameOffset--;
                                nameList[nSlot][nNameOffset] = '\0';
                            }
                        }
                    }
                }
            }
        }

        // loc_399FD:
        menu_DoPlasma();

        int arg_5E = ((int)totalclock / 30) & 1;

        int y = 90;
        int arg_42 = 98;

        for (int i = 0; i < 5; i++)
        {
            overwritesprite(55, y, kMenuBlankTitleTile, (i != nSlot) * 31, 2, kPalNormal);
            int nTextWidth = myprintext(63, arg_42, nameList[i], 0);

            // flash a full-stop to show the current typing position
            if (arg_5E != 0 && nSlot == i)
            {
                myprintext(nTextWidth, arg_42, ".", 0);
            }

            arg_42 += 22;
            y += 22;
        }
    }
}

int menu_LoadGameMenu()
{
    char nameList[5][25];

    int nSlot = 0;

    FILE *fp = fopen(kSaveFileName, "rb");
    if (fp == NULL)
    {
        memset(nameList, 0, sizeof(nameList));
    }
    else
    {
        fread(nameList, sizeof(nameList), 1, fp);
        fclose(fp);
    }

    while (1)
    {
        menu_DoPlasma();

        HandleAsync();

        overwritesprite(80, 65, kMenuLoadGameTile, 0, 2, kPalNormal);

        int spriteY = 90;
        int textY = 98;

        for (int i = 0; i < kMaxSaveSlots; i++)
        {
            int8_t shade = ((Sin((int)totalclock << 4) >> 9)* (i == nSlot)) + ((i != nSlot) * 31);
            overwritesprite(55, spriteY, kMenuBlankTitleTile, shade, 2, kPalNormal);

            myprintext(63, textY, nameList[i], 0);
            textY += 22;
            spriteY += 22;
        }

        int y = (nSlot * 22) + 78;

        overwritesprite(35,  y, kMenuCursorTile, 0, 2, kPalNormal);
        overwritesprite(233, y, kMenuCursorTile, 0, 10, kPalNormal);
        videoNextPage();

        if (KB_KeyDown[sc_Escape])
        {
            PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
            KB_KeyDown[sc_Escape] = 0;
            return -1;
        }

        if (KB_KeyDown[sc_UpArrow])
        {
            PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            if (nSlot > 0) {
                nSlot--;
            }
            else {
                nSlot = kMaxSaveSlots - 1;
            }

            KB_KeyDown[sc_UpArrow] = 0;
        }

        if (KB_KeyDown[sc_DownArrow]) // checkme - is 0x5b in disassembly
        {
            PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            if (nSlot < kMaxSaveSlots - 1) {
                nSlot++;
            }
            else {
                nSlot = 0;
            }

            KB_KeyDown[sc_DownArrow] = 0;
        }

        if (!KB_KeyDown[sc_Return]) {
            continue;
        }

        PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
        KB_KeyDown[sc_Return] = 0;
        KB_ClearKeysDown();
        KB_FlushKeyboardQueue();

        if (nameList[nSlot][0] != '\0')
        {
            PlayLocalSound(StaticSound[33], 0);
            return nSlot;
        }

        PlayLocalSound(4, 0);
    }
}

void menu_ResetKeyTimer()
{
    keytimer = (int)totalclock + 2400;
}

void menu_GameLoad2(buildvfs_kfd hFile, bool bIsDemo)
{
    if (bIsDemo)
    {
        demo_header header;
        kread(hFile, &header, sizeof(demo_header));

        GameStats.nMap = header.nMap;
        GameStats.nWeapons = B_LITTLE16(header.nWeapons);
        GameStats.nCurrentWeapon = B_LITTLE16(header.nCurrentWeapon);
        GameStats.clip = B_LITTLE16(header.clip);
        GameStats.items = B_LITTLE16(header.items);
        GameStats.player.nHealth = B_LITTLE16(header.nHealth);
        GameStats.player.nFrame = B_LITTLE16(header.nFrame);
        GameStats.player.nAction = B_LITTLE16(header.nAction);
        GameStats.player.nSprite = B_LITTLE16(header.nSprite);
        GameStats.player.bIsMummified = B_LITTLE16(header.bIsMummified);
        GameStats.player.someNetVal = B_LITTLE16(header.someNetVal);
        GameStats.player.invincibility = B_LITTLE16(header.invincibility);
        GameStats.player.nAir = B_LITTLE16(header.nAir);
        GameStats.player.nSeq = B_LITTLE16(header.nSeq);
        GameStats.player.nMaskAmount = B_LITTLE16(header.nMaskAmount);
        GameStats.player.keys = B_LITTLE16(header.keys);
        GameStats.player.nMagic = B_LITTLE16(header.nMagic);
        Bmemcpy(GameStats.player.items, header.item, sizeof(header.item));

        for (int i = 0; i < 7; i++)
        {
            GameStats.player.nAmmo[i] = B_LITTLE16(header.nAmmo[i]);
        }

        Bmemcpy(GameStats.player.pad, header.pad, sizeof(header.pad));
        GameStats.player.nCurrentWeapon = B_LITTLE16(header.nCurrentWeapon2);
        GameStats.player.nWeaponFrame = B_LITTLE16(header.nWeaponFrame);
        GameStats.player.bIsFiring = B_LITTLE16(header.bIsFiring);
        GameStats.player.nNewWeapon = B_LITTLE16(header.nNewWeapon);
        GameStats.player.nWeaponState = B_LITTLE16(header.nWeaponState);
        GameStats.player.nLastWeapon = B_LITTLE16(header.nLastWeapon);
        GameStats.player.nRun = B_LITTLE16(header.nRun);
        GameStats.nLives = B_LITTLE16(header.nLives);
    }
    else {
        kread(hFile, &GameStats, sizeof(GameStats));
    }

    nPlayerWeapons[nLocalPlayer] = GameStats.nWeapons;

    PlayerList[nLocalPlayer].nCurrentWeapon = GameStats.nCurrentWeapon;
    nPlayerClip[nLocalPlayer] = GameStats.clip;

    int nPistolBullets = PlayerList[nLocalPlayer].nAmmo[kWeaponPistol];
    if (nPistolBullets >= 6) {
        nPistolBullets = 6;
    }

    nPistolClip[nLocalPlayer] = nPistolBullets;

    memcpy(&PlayerList[nLocalPlayer], &GameStats.player, sizeof(Player));

    nPlayerItem[nLocalPlayer]  = GameStats.items;
    nPlayerLives[nLocalPlayer] = GameStats.nLives;

    SetPlayerItem(nLocalPlayer, nPlayerItem[nLocalPlayer]);
    CheckClip(nLocalPlayer);
}

short menu_GameLoad(int nSlot)
{
    memset(&GameStats, 0, sizeof(GameStats));

    buildvfs_kfd hFile = kopen4loadfrommod(kSaveFileName, 0);
    if (hFile < 0) {
        return 0;
    }

    klseek(hFile, 125, SEEK_SET);
    klseek(hFile, nSlot * sizeof(GameStats), SEEK_CUR);

    menu_GameLoad2(hFile);
    kclose(hFile);

#ifdef PCEXHUMED_GAMESTATION_GO
    menu_SavePosRead(nSlot);
#endif

    return GameStats.nMap;
}

void menu_DemoGameSave(FILE* fp)
{
    demo_header dh;
    memset(&dh, 0, sizeof(dh));

    Player* pPlayer = &PlayerList[nLocalPlayer];

    dh.nMap = (uint8_t)levelnew;
    dh.nWeapons = B_LITTLE16(nPlayerWeapons[nLocalPlayer]);
    dh.nCurrentWeapon = B_LITTLE16(pPlayer->nCurrentWeapon);
    dh.clip   = B_LITTLE16(nPlayerClip[nLocalPlayer]);
    dh.items  = B_LITTLE16(nPlayerItem[nLocalPlayer]);
    dh.nLives = B_LITTLE16(nPlayerLives[nLocalPlayer]);

    dh.nHealth = B_LITTLE16(pPlayer->nHealth);
    dh.nFrame = B_LITTLE16(pPlayer->nFrame);
    dh.nAction = B_LITTLE16(pPlayer->nAction);
    dh.nSprite = B_LITTLE16(pPlayer->nSprite);
    dh.bIsMummified = B_LITTLE16(pPlayer->bIsMummified);
    dh.someNetVal = B_LITTLE16(pPlayer->someNetVal);
    dh.invincibility = B_LITTLE16(pPlayer->invincibility);
    dh.nAir = B_LITTLE16(pPlayer->nAir);
    dh.nSeq = B_LITTLE16(pPlayer->nSeq);
    dh.nMaskAmount = B_LITTLE16(pPlayer->nMaskAmount);
    dh.keys = B_LITTLE16(pPlayer->keys);
    dh.nMagic = B_LITTLE16(pPlayer->nMagic);

    Bmemcpy(dh.item, pPlayer->items, sizeof(pPlayer->items));
    for (int i = 0; i < 7; i++)
    {
        dh.nAmmo[i] = B_LITTLE16(pPlayer->nAmmo[i]);
    }
    Bmemcpy(dh.pad, pPlayer->pad, sizeof(pPlayer->pad));

    dh.nCurrentWeapon2 = B_LITTLE16(pPlayer->nCurrentWeapon);
    dh.nWeaponFrame = B_LITTLE16(pPlayer->nWeaponFrame);
    dh.bIsFiring = B_LITTLE16(pPlayer->bIsFiring);
    dh.nNewWeapon  = B_LITTLE16(pPlayer->nNewWeapon);
    dh.nWeaponState  = B_LITTLE16(pPlayer->nWeaponState);
    dh.nLastWeapon  = B_LITTLE16(pPlayer->nLastWeapon);
    dh.nRun = B_LITTLE16(pPlayer->nRun);

    fwrite(&dh, sizeof(dh), 1, fp);
}

void menu_GameSave2(FILE *fp)
{
    memset(&GameStats, 0, sizeof(GameStats));

    GameStats.nMap = (uint8_t)(levelnew >= 0 ? levelnew : levelnum); // levelnew is -1 while a level is in progress
    GameStats.nWeapons = nPlayerWeapons[nLocalPlayer];
    GameStats.nCurrentWeapon = PlayerList[nLocalPlayer].nCurrentWeapon;
    GameStats.clip   = nPlayerClip[nLocalPlayer];
    GameStats.items  = nPlayerItem[nLocalPlayer];
    GameStats.nLives = nPlayerLives[nLocalPlayer];

    memcpy(&GameStats.player, &PlayerList[nLocalPlayer], sizeof(GameStats.player));

    fwrite(&GameStats, sizeof(GameStats), 1, fp);
}

void menu_GameSave(int nSaveSlot)
{
    if (nSaveSlot < 0) {
        return;
    }

    FILE *fp = fopen(kSaveFileName, "rb+");
    if (fp != NULL)
    {
        fseek(fp, 125, SEEK_SET); // skip save slot names
        fseek(fp, sizeof(GameStat) * nSaveSlot, SEEK_CUR);
        menu_GameSave2(fp);
        fclose(fp);

#ifdef PCEXHUMED_GAMESTATION_GO
        // Level-start autosaves have no mid-level position; the autosave made
        // right after loading a slot must keep the position that was loaded.
        if (bSaveMidLevel)
        {
            SavePosEntry entry;
            menu_SavePosCapture(&entry);
            menu_SavePosWrite(nSaveSlot, &entry);

            char path[32];
            menu_StatePath(nSaveSlot, path, sizeof(path));
            if (!LoadSave::SaveGame(path)) {
                remove(path);
            }
        }
        else if ((bPendingPos || bPendingState) && nPendingSlot == nSaveSlot) {
            // just loaded this slot: keep what was loaded
        }
        else {
            menu_SavePosClear(nSaveSlot);
        }
#endif
    }
}

void menu_ResetZoom()
{
    zoomsize = 0;
    PlayLocalSound(StaticSound[kSoundItemUse], 0);
}

#ifdef PCEXHUMED_GAMESTATION_GO

// Saves the game in progress to a chosen slot, from anywhere in a level. Like
// the autosave, loading it restarts that level with the saved player state.
static bool menu_SaveGameMenu()
{
    char nameList[kMaxSaveSlots][kMaxSaveSlotChars];
    memset(nameList, 0, sizeof(nameList));

    FILE *fp = fopen(kSaveFileName, "rb");
    if (fp != NULL)
    {
        if (fread(nameList, sizeof(nameList), 1, fp) != 1) {
            memset(nameList, 0, sizeof(nameList));
        }
        fclose(fp);
    }

    int nSlot = (SavePosition >= 0 && SavePosition < kMaxSaveSlots) ? SavePosition : 0;
    int nSavedClock = 0;

    KB_ClearKeysDown();
    KB_FlushKeyboardQueue();

    while (1)
    {
        HandleAsync();
        menu_DoPlasma();

        if (waloff[kMenuSaveGameTile]) {
            overwritesprite(80, 65, kMenuSaveGameTile, 0, 2, kPalNormal);
        }
        else {
            overwritesprite(80, 65, kMenuBlankTitleTile, 0, 2, kPalNormal);
            myprintext(100, 73, "SAVE GAME", 0);
        }

        if (nSavedClock) {
            myprintext(160 - MyGetStringWidth("GAME SAVED") / 2, 46, "GAME SAVED", 0);
        }

        int spriteY = 90;
        int textY = 98;

        for (int i = 0; i < kMaxSaveSlots; i++)
        {
            int8_t shade = ((Sin((int)totalclock << 4) >> 9) * (i == nSlot)) + ((i != nSlot) * 31);
            overwritesprite(55, spriteY, kMenuBlankTitleTile, shade, 2, kPalNormal);

            myprintext(63, textY, nameList[i], 0);
            textY += 22;
            spriteY += 22;
        }

        int y = (nSlot * 22) + 78;

        overwritesprite(35,  y, kMenuCursorTile, 0, 2, kPalNormal);
        overwritesprite(233, y, kMenuCursorTile, 0, 10, kPalNormal);
        videoNextPage();

        // show the confirmation briefly, then hand back to the menu
        if (nSavedClock)
        {
            if ((int)totalclock - nSavedClock > 90)
            {
                KB_ClearKeysDown();
                KB_FlushKeyboardQueue();
                return true;
            }
            continue;
        }

        if (KB_KeyDown[sc_Escape])
        {
            PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
            KB_KeyDown[sc_Escape] = 0;
            return false;
        }

        if (KB_KeyDown[sc_UpArrow])
        {
            PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            nSlot = (nSlot + kMaxSaveSlots - 1) % kMaxSaveSlots;
            KB_KeyDown[sc_UpArrow] = 0;
        }

        if (KB_KeyDown[sc_DownArrow])
        {
            PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            nSlot = (nSlot + 1) % kMaxSaveSlots;
            KB_KeyDown[sc_DownArrow] = 0;
        }

        if (!KB_KeyDown[sc_Return] && !KB_KeyDown[sc_Space]) {
            continue;
        }

        PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
        KB_ClearKeysDown();
        KB_FlushKeyboardQueue();

        char *pName = nameList[nSlot];
        memset(pName, 0, kMaxSaveSlotChars);
        Bsnprintf(pName, kMaxSaveSlotChars, "PLAYER %d LEVEL %d", nSlot + 1, (int)levelnum);
        if (MyGetStringWidth(pName) > tilesiz[kMenuBlankTitleTile].x - 10) {
            Bsnprintf(pName, kMaxSaveSlotChars, "PLAYER %d", nSlot + 1);
        }

        fp = fopen(kSaveFileName, "rb+");
        if (fp == NULL)
        {
            // no save file yet (e.g. game started from the command line): create a blank one
            const char endMark = 0xF;
            char blankNames[kMaxSaveSlots][kMaxSaveSlotChars];
            memset(blankNames, 0, sizeof(blankNames));
            memset(&GameStats, 0, sizeof(GameStat));

            fp = fopen(kSaveFileName, "wb+");
            if (fp == NULL) {
                PlayLocalSound(4, 0);
                continue;
            }

            fwrite(blankNames, sizeof(blankNames), 1, fp);
            for (int i = 0; i < kMaxSaveSlots; i++) {
                fwrite(&GameStats, sizeof(GameStats), 1, fp);
            }
            fwrite(&endMark, sizeof(endMark), 1, fp);
        }

        fseek(fp, 0, SEEK_SET);
        fwrite(nameList, sizeof(nameList), 1, fp);
        fclose(fp);

        bSaveMidLevel = true;
        menu_GameSave(nSlot);
        bSaveMidLevel = false;

        PlayLocalSound(StaticSound[33], 0);
        nSavedClock = (int)totalclock;
    }
}

#endif

#ifdef PCEXHUMED_GAMESTATION_GO

// ---------------------------------------------------------------------------
// Options menu (AGSG): the stock game has none, so the titles are composed
// at runtime from lettering in the existing menu tiles and every row edits
// a live setting that is persisted to pcexhumed.cfg / pcexhumed_cvars.cfg.
// ---------------------------------------------------------------------------

#define kOptionsTitleTile 4080 // 4080..4083: GAME, DISPLAY, SOUND, CONTROL

struct MenuOption
{
    const char *label;
    int (*get)();
    void (*set)(int);
    int min, max, step;
    const char *const *names; // optional value names, indexed from min
    void (*action)();         // if set the row opens a sub-screen instead of changing a value
};

struct MenuOptionPage
{
    const char *title;
    int tile;
    const MenuOption *options;
    int count;
};

static bool menu_BuildTitleTile(int nTile, const char *text)
{
    if (waloff[nTile])
        return true;

    static const int kGap = 2, kSpace = 7;
    static const int kInteriorX0 = 5, kInteriorX1 = 203, kInteriorY0 = 3, kInteriorY1 = 16;
    bool isText[256] = {};
    for (uint8_t i : kMenuTextIdx)
        isText[i] = true;

    for (int t : kMenuGlyphTiles)
    {
        tileLoad(t);
        if (!waloff[t])
            return false;
    }

    int const w = 209, h = 21;
    if (tilesiz[kMenuBlankTitleTile].x != w || tilesiz[kMenuBlankTitleTile].y != h)
        return false;

    auto findLetter = [](char c) -> int { return menu_FindGlyph(c); };

    int total = -kGap;
    for (const char *p = text; *p; p++)
    {
        if (*p == ' ') { total += kSpace + kGap; continue; }
        int const l = findLetter(*p);
        if (l < 0)
            return false;
        total += kMenuGlyphs[l].x1 - kMenuGlyphs[l].x0 + 1 + kGap;
    }

    if (!tileCreate(nTile, w, h))
        return false;

    uint8_t *dst = (uint8_t *)waloff[nTile];
    memcpy(dst, (uint8_t const *)waloff[kMenuBlankTitleTile], w * h);

    int cx = kInteriorX0 + ((kInteriorX1 - kInteriorX0 + 1) - total) / 2;
    for (const char *p = text; *p; p++)
    {
        if (*p == ' ') { cx += kSpace + kGap; continue; }

        auto const &g = kMenuGlyphs[findLetter(*p)];
        uint8_t const *src = (uint8_t const *)waloff[g.tile];
        int const srcH = tilesiz[g.tile].y;
        for (int x = g.x0; x <= g.x1; x++)
            for (int y = kInteriorY0; y <= kInteriorY1; y++)
            {
                // the PLAYER tile's 'Y' overlaps the neighbouring 'A' at its lower left
                if (g.c == 'Y' && x < 78 && y > 11)
                    continue;

                uint8_t const c = src[x * srcH + y];
                if (isText[c])
                    dst[(cx + x - g.x0) * h + y] = c;
            }
        cx += g.x1 - g.x0 + 1 + kGap;
    }

    tileInvalidate(nTile, -1, -1);
    return true;
}

static void menu_DrawOptionBar(int y, int nTile, const char *label, int shade)
{
    if (waloff[nTile])
    {
        overwritesprite(55, y, nTile, shade, 2, kPalNormal);
        return;
    }

    overwritesprite(55, y, kMenuBlankTitleTile, shade, 2, kPalNormal);
    myprintext(63, y + 8, label, 0);
}

static const char *const kOffOn[]       = { "OFF", "ON" };
static const char *const kRunKeyNames[] = { "CLASSIC", "MODERN" };
static const char *const kMouseLook[]   = { "TOGGLE", "HOLD" };

static int menu_Level20(int vol) { return clamp((vol * 20 + 126) / 252, 0, 20); }

static const MenuOption kGameOptions[] = {
    { "AUTO RUN",   []() -> int { return auto_run; },        [](int v) { auto_run = v; },        0, 1, 1, kOffOn },
    { "RUN KEY",    []() -> int { return runkey_mode; },     [](int v) { runkey_mode = v; },     0, 1, 1, kRunKeyNames },
    { "CROSSHAIR",  []() -> int { return gShowCrosshair; },  [](int v) { gShowCrosshair = v; },  0, 1, 1, kOffOn },
};

static const MenuOption kDisplayOptions[] = {
    { "BRIGHTNESS", []() -> int { return nGamma; },          [](int v) { nGamma = v; mysetbrightness((uint8_t)v); }, 0, 4, 1, nullptr },
    { "FOV",        []() -> int { return gFov; },            [](int v) { gFov = v; },            60, 140, 5, nullptr },
    { "SHOW FPS",   []() -> int { return r_showfps != 0; },  [](int v) { r_showfps = v; },       0, 1, 1, kOffOn },
};

static const MenuOption kSoundOptions[] = {
    { "MUSIC VOL",  []() -> int { return menu_Level20(MusicVolume); },
                    [](int v) { MusicVolume = v * 252 / 20; setCDaudiovolume(MusicVolume); },       0, 20, 1, nullptr },
    { "FX VOLUME",  []() -> int { return menu_Level20(FXVolume); },
                    [](int v) { FXVolume = v * 252 / 20; SetMasterFXVolume(FXVolume); },            0, 20, 1, nullptr },
    { "SOUND FX",   []() -> int { return SoundToggle; },     [](int v) { SoundToggle = v; },     0, 1, 1, kOffOn },
};

static void menu_SetStickDeadZone(int v)
{
    for (int i = 0; i < MAXJOYAXES; i++)
    {
        JoystickAnalogueDead[i] = v * 500;
        JOYSTICK_SetDeadZone(i, JoystickAnalogueDead[i], JoystickAnalogueSaturate[i]);
    }
}

static void menu_SetStickSpeed(int firstAxis, int v)
{
    for (int i = firstAxis; i < firstAxis + 2; i++)
    {
        JoystickAnalogueScale[i] = v * 65536 / 100;
        CONTROL_SetAnalogAxisScale(i, JoystickAnalogueScale[i], controldevice_joystick);
    }
}

static void menu_KeyListMenu();

static const MenuOption kControlOptions[] = {
    { "CONFIGURE BUTTONS", nullptr, nullptr, 0, 0, 1, nullptr, menu_KeyListMenu },
    { "MOUSE SPEED", []() -> int { return Blrintf(CONTROL_MouseSensitivity * 100.f / DEFAULTMOUSESENSITIVITY); },
                     [](int v) { CONTROL_MouseSensitivity = v * DEFAULTMOUSESENSITIVITY / 100.f; }, 10, 400, 10, nullptr },
    { "INVERT Y",    []() -> int { return mouseflip; },       [](int v) { mouseflip = v; },       0, 1, 1, kOffOn },
    { "MOUSE LOOK",  []() -> int { return mouseaiming; },     [](int v) { mouseaiming = v; },     0, 1, 1, kMouseLook },
    { "DEAD ZONE",   []() -> int { return clamp(JoystickAnalogueDead[0] / 500, 0, 20); },
                     [](int v) { menu_SetStickDeadZone(v); },                                     0, 20, 1, nullptr },
    { "MOVE SPEED",  []() -> int { return JoystickAnalogueScale[0] * 100 / 65536; },
                     [](int v) { menu_SetStickSpeed(0, v); },                                     20, 300, 10, nullptr },
    { "LOOK SPEED",  []() -> int { return JoystickAnalogueScale[2] * 100 / 65536; },
                     [](int v) { menu_SetStickSpeed(2, v); },                                     20, 300, 10, nullptr },
};

static const MenuOptionPage kOptionPages[] = {
    { "GAME SETUP",    kOptionsTitleTile + 0, kGameOptions,    (int)ARRAY_SIZE(kGameOptions) },
    { "DISPLAY SETUP", kOptionsTitleTile + 1, kDisplayOptions, (int)ARRAY_SIZE(kDisplayOptions) },
    { "SOUND SETUP",   kOptionsTitleTile + 2, kSoundOptions,   (int)ARRAY_SIZE(kSoundOptions) },
    { "CONTROL SETUP", kOptionsTitleTile + 3, kControlOptions, (int)ARRAY_SIZE(kControlOptions) },
};

static void menu_OptionValueText(const MenuOption &o, char *buf, size_t size)
{
    if (o.action)
    {
        Bsnprintf(buf, size, ">>");
        return;
    }

    int const v = clamp(o.get(), o.min, o.max);
    if (o.names)
        Bsnprintf(buf, size, "%s", o.names[(v - o.min) / o.step]);
    else
        Bsnprintf(buf, size, "%d", v);
}

static bool menu_OptionsDirty;

static void menu_OptionsSave()
{
    if (!menu_OptionsDirty)
        return;

    menu_OptionsDirty = false;
    CONFIG_WriteSetup(2);
}

// Copies a key/function name using only glyphs the menu font has.
static void menu_FontText(const char *src, char *dst, size_t size)
{
    size_t n = 0;
    for (; *src && n + 1 < size; src++)
    {
        char c = *src;
        if (c == '_')
            c = ' ';
        else if (c >= 'a' && c <= 'z')
            c -= 32;
        else if (c < 32 || c > 95)
            c = '?';
        dst[n++] = c;
    }
    dst[n] = '\0';
}

static void menu_CenterText(int y, const char *text)
{
    char buf[64];
    menu_FontText(text, buf, sizeof(buf));
    myprintext(160 - MyGetStringWidth(buf) / 2, y, buf, 0);
}

// Controller buttons that can be assigned to a game function. Start stays
// the menu/escape button, so it is not offered.
// Home (MISC) is bindable here; it only quits from the top-level menu.
static const int8_t kBindableButtons[] = {
    CONTROLLER_BUTTON_A, CONTROLLER_BUTTON_B, CONTROLLER_BUTTON_X, CONTROLLER_BUTTON_Y,
    CONTROLLER_BUTTON_BACK, CONTROLLER_BUTTON_GUIDE, CONTROLLER_BUTTON_PADDLE1,
    CONTROLLER_BUTTON_LEFTSHOULDER, CONTROLLER_BUTTON_RIGHTSHOULDER,
    GSG_JOYBUTTON_LTRIGGER, GSG_JOYBUTTON_RTRIGGER,
    CONTROLLER_BUTTON_DPAD_UP, CONTROLLER_BUTTON_DPAD_DOWN, CONTROLLER_BUTTON_DPAD_LEFT, CONTROLLER_BUTTON_DPAD_RIGHT,
    CONTROLLER_BUTTON_LEFTSTICK, CONTROLLER_BUTTON_RIGHTSTICK, CONTROLLER_BUTTON_MISC,
};

static uint32_t menu_BindableMask()
{
    uint32_t mask = 0;
    for (int8_t b : kBindableButtons)
        mask |= 1u << b;
    return mask;
}

static const char *menu_ButtonName(int button)
{
    char const *s = joyGetName(1, button);
    return s ? s : "?";
}

// Buttons currently assigned to a game function, most recently listed first.
static int menu_FunctionButtons(int func, int *out, int maxOut)
{
    int n = 0;
    for (int b = 0; b < MAXJOYBUTTONSANDHATS && n < maxOut; b++)
        if (JoystickFunctions[b][0] == func)
            out[n++] = b;
    return n;
}

static void menu_SetButtonFunction(int button, int func)
{
    JoystickFunctions[button][0] = func;
    CONTROL_MapButton(func, button, 0, controldevice_joystick);
}

// The AGSG keypad (built-in and wireless) sends the number-row scancodes,
// so a digit key can be bound to a function like a button.
static void menu_SetKeypadKey(int func, int key)
{
    for (int i = 0; i < kMaxGameFunctions; i++)
    {
        if (i == func)
            continue;
        for (int s = 0; s < 2; s++)
            if (KeyboardKeys[i][s] == key)
            {
                KeyboardKeys[i][s] = 0xff;
                CONFIG_MapKey(i, 0xff, key, 0xff, 0);
            }
    }

    int slot = -1;
    for (int s = 0; s < 2 && slot < 0; s++)
        if (KeyboardKeys[func][s] >= sc_1 && KeyboardKeys[func][s] <= sc_0)
            slot = s;
    for (int s = 0; s < 2 && slot < 0; s++)
        if (KeyboardKeys[func][s] == 0xff || !KeyboardKeys[func][s])
            slot = s;
    if (slot < 0)
        slot = 1;

    uint8_t const old = KeyboardKeys[func][slot];
    KeyboardKeys[func][slot] = key;
    CONFIG_MapKey(func, key, old, 0xff, 0);
}

static void menu_ClearKeypadKeys(int func)
{
    for (int s = 0; s < 2; s++)
    {
        int const key = KeyboardKeys[func][s];
        if (key >= sc_1 && key <= sc_0)
        {
            KeyboardKeys[func][s] = 0xff;
            CONFIG_MapKey(func, 0xff, key, 0xff, 0);
        }
    }
}

// Wide wooden bar built from the stock 209px one: the end caps are kept and
// the middle is mirrored out to the new width so there is no visible seam.
#define kWideBarTile 4084
static const int kWideBarW = 280;

static bool menu_BuildWideBar()
{
    if (waloff[kWideBarTile])
        return true;

    tileLoad(kMenuBlankTitleTile);
    if (!waloff[kMenuBlankTitleTile])
        return false;

    int const sw = tilesiz[kMenuBlankTitleTile].x, h = tilesiz[kMenuBlankTitleTile].y;
    static const int kCap = 10;
    int const mid = sw - 2 * kCap;
    if (mid <= 0 || !tileCreate(kWideBarTile, kWideBarW, h))
        return false;

    uint8_t const *src = (uint8_t const *)waloff[kMenuBlankTitleTile];
    uint8_t *dst = (uint8_t *)waloff[kWideBarTile];

    for (int x = 0; x < kWideBarW; x++)
    {
        int sx;
        if (x < kCap)
            sx = x;
        else if (x >= kWideBarW - kCap)
            sx = sw - (kWideBarW - x);
        else
        {
            int const p = (x - kCap) % (2 * mid);
            sx = kCap + (p < mid ? p : 2 * mid - 1 - p);
        }
        memcpy(dst + x * h, src + sx * h, h);
    }

    tileInvalidate(kWideBarTile, -1, -1);
    return true;
}

// Button remapping: one wooden bar per game function showing up to two of
// the AGSG's buttons. A starts a capture, X clears, B/Start leaves.
static void menu_KeyListMenu()
{
    static const int kRowTop = 14, kRowStep = 22, kVisibleRows = 7, kPageStep = 6;
    static const int kBarX = 20;

    int nSel = 0, nTop = 0;
    bool bScan = false;
    uint32_t prevButtons = 0;
    uint32_t const bindable = menu_BindableMask();
    bool const wide = menu_BuildWideBar();
    int const barTile = wide ? kWideBarTile : kMenuBlankTitleTile;
    int const barW = wide ? kWideBarW : tilesiz[kMenuBlankTitleTile].x;
    int const barX = wide ? kBarX : 55;

    auto flushInput = []() {
        KB_FlushKeyboardQueue();
        KB_FlushKeyboardQueueScans();
        KB_ClearKeysDown();
        KB_LastScan = 0;
    };

    flushInput();

    while (1)
    {
        HandleAsync();
        menu_DoPlasma();

        for (int i = 0; i < kVisibleRows && nTop + i < kMaxGameFunctions; i++)
        {
            int const f = nTop + i;
            int const y = kRowTop + i * kRowStep;
            bool const selected = (f == nSel);
            int8_t const shade = ((Sin((int)totalclock << 4) >> 9) * selected) + (!selected * 31);

            overwritesprite(barX, y, barTile, shade, 2, kPalNormal);

            char label[40], value[64];
            menu_FontText(CONFIG_FunctionNumToName(f), label, sizeof(label));

            int btns[2];
            int const nBtns = menu_FunctionButtons(f, btns, 2);

            // the AGSG keypad sends the number-row scancodes, so those keys are shown as keypad digits
            char keypad[16] = "";
            for (int s = 0; s < 2 && !keypad[0]; s++)
            {
                int const key = KeyboardKeys[f][s];
                if (key >= sc_1 && key <= sc_0)
                    Bsnprintf(keypad, sizeof(keypad), "KEYPAD %d", key == sc_0 ? 0 : key - sc_1 + 1);
            }

            if (selected && bScan)
                Bsnprintf(value, sizeof(value), "%s", ((int)totalclock & 32) ? "PRESS A BUTTON" : "");
            else if (nBtns == 2)
                Bsnprintf(value, sizeof(value), "%s, %s", menu_ButtonName(btns[0]), menu_ButtonName(btns[1]));
            else if (nBtns == 1 && keypad[0])
                Bsnprintf(value, sizeof(value), "%s, %s", menu_ButtonName(btns[0]), keypad);
            else if (nBtns == 1)
                Bsnprintf(value, sizeof(value), "%s", menu_ButtonName(btns[0]));
            else
                Bsnprintf(value, sizeof(value), "%s", keypad[0] ? keypad : "UNBOUND");

            char text[64];
            menu_FontText(value, text, sizeof(text));

            int const rowWidth = barW - 20;
            if (MyGetStringWidth(label) + MyGetStringWidth(text) + 8 > rowWidth && nBtns >= 1 && !(selected && bScan))
                menu_FontText(menu_ButtonName(btns[0]), text, sizeof(text));

            while (strlen(label) > 3 && MyGetStringWidth(label) + MyGetStringWidth(text) + 8 > rowWidth)
                label[strlen(label) - 1] = '\0';

            myprintext(barX + 8, y + 8, label, 0);
            myprintext(barX + barW - 12 - MyGetStringWidth(text), y + 8, text, 0);
        }

        int const cursorY = kRowTop + (nSel - nTop) * kRowStep - 12;
        overwritesprite(barX - 20, cursorY, kMenuCursorTile, 0, 2, kPalNormal);
        overwritesprite(barX + barW - 31, cursorY, kMenuCursorTile, 0, 10, kPalNormal);

        menu_CenterText(172, bScan ? "PRESS A BUTTON  -  START CANCELS" : "");
        menu_CenterText(186, bScan ? "" : "A - CHANGE   X - CLEAR   B - BACK");

        videoNextPage();

        uint32_t const buttons = joystick.isGameController ? (uint32_t)JOYSTICK_GetControllerButtons() : 0;
        uint32_t const pressed = buttons & ~prevButtons;
        prevButtons = buttons;

        if (bScan)
        {
            // B and A also arrive as injected Escape/Return menu keys; they
            // are legitimate bindings here, so only Start (or a real Esc) cancels.
            bool const startPressed = pressed & (1u << CONTROLLER_BUTTON_START);
            bool const realEscape = KB_KeyDown[sc_Escape] && !(buttons & (1u << CONTROLLER_BUTTON_B));

            int digitKey = 0;
            for (int k = sc_1; k <= sc_0 && !digitKey; k++)
                if (KB_KeyDown[k])
                    digitKey = k;

            if (startPressed || realEscape)
            {
                PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                flushInput();
                bScan = false;
            }
            else if (digitKey)
            {
                menu_SetKeypadKey(nSel, digitKey);
                menu_OptionsDirty = true;

                PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                flushInput();
                bScan = false;
            }
            else if (pressed & bindable)
            {
                int button = 0;
                while (!((pressed & bindable) & (1u << button)))
                    button++;

                // new button first; keep at most one earlier button for the function
                int old[2];
                int const nOld = menu_FunctionButtons(nSel, old, 2);
                int keep = -1;
                for (int k = 0; k < nOld; k++)
                    if (old[k] != button) { keep = old[k]; break; }
                for (int k = 0; k < nOld; k++)
                    if (old[k] != button && old[k] != keep && old[k] != CONTROLLER_BUTTON_START)
                        menu_SetButtonFunction(old[k], -1);

                menu_SetButtonFunction(button, nSel);
                if (keep >= 0)
                    menu_SetButtonFunction(keep, nSel);
                menu_OptionsDirty = true;

                PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                flushInput();
                bScan = false;
            }
            else
            {
                // swallow the injected menu keys while waiting for a button
                KB_KeyDown[sc_UpArrow] = KB_KeyDown[sc_DownArrow] = 0;
                KB_KeyDown[sc_LeftArrow] = KB_KeyDown[sc_RightArrow] = 0;
                KB_KeyDown[sc_Return] = KB_KeyDown[sc_Space] = 0;
                KB_KeyDown[sc_Escape] = 0;
                KB_LastScan = 0;
            }
            continue;
        }

        if (KB_KeyDown[sc_Escape] || (pressed & (1u << CONTROLLER_BUTTON_START)))
        {
            PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
            KB_KeyDown[sc_Escape] = 0;
            menu_OptionsSave();
            return;
        }

        int step = 0;
        if (KB_KeyDown[sc_UpArrow])   step = -1;
        if (KB_KeyDown[sc_DownArrow]) step = 1;
        if (KB_KeyDown[sc_PgUp] || (pressed & (1u << CONTROLLER_BUTTON_LEFTSHOULDER)))   step = -kPageStep;
        if (KB_KeyDown[sc_PgDn] || (pressed & (1u << CONTROLLER_BUTTON_RIGHTSHOULDER))) step = kPageStep;

        if (step)
        {
            if (abs(step) == 1)
                nSel = (nSel + step + kMaxGameFunctions) % kMaxGameFunctions;
            else
                nSel = clamp(nSel + step, 0, kMaxGameFunctions - 1);

            if (nSel < nTop) nTop = nSel;
            if (nSel >= nTop + kVisibleRows) nTop = nSel - kVisibleRows + 1;

            PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            KB_KeyDown[sc_UpArrow] = KB_KeyDown[sc_DownArrow] = 0;
            KB_KeyDown[sc_PgUp] = KB_KeyDown[sc_PgDn] = 0;
        }

        // sideways pulses (trackball/D-pad) are not used on this screen
        KB_KeyDown[sc_LeftArrow] = KB_KeyDown[sc_RightArrow] = 0;

        // X and Y also arrive as an injected Return; only A (or a real Return) starts a capture
        bool const nonA = pressed & ((1u << CONTROLLER_BUTTON_X) | (1u << CONTROLLER_BUTTON_Y));
        if (nonA)
            KB_KeyDown[sc_Return] = KB_KeyDown[sc_Space] = 0;

        if (KB_KeyDown[sc_Delete] || KB_KeyDown[sc_BackSpace] || (pressed & (1u << CONTROLLER_BUTTON_X)))
        {
            int cur[2];
            int const nCur = menu_FunctionButtons(nSel, cur, 2);
            for (int k = 0; k < nCur; k++)
                if (cur[k] != CONTROLLER_BUTTON_START)
                    menu_SetButtonFunction(cur[k], -1);
            menu_ClearKeypadKeys(nSel);
            menu_OptionsDirty = true;

            PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            KB_KeyDown[sc_Delete] = KB_KeyDown[sc_BackSpace] = 0;
        }

        if ((KB_KeyDown[sc_Return] || KB_KeyDown[sc_Space]) && !(buttons & (1u << CONTROLLER_BUTTON_START)))
        {
            PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
            flushInput();
            bScan = true;
        }
    }
}

static void menu_OptionsPageMenu(const MenuOptionPage &page)
{
    static const int kRowTop = 88, kRowStep = 22, kVisibleRows = 5;

    int nSel = 0, nTop = 0;

    while (1)
    {
        HandleAsync();
        menu_DoPlasma();

        menu_DrawOptionBar(62, page.tile, page.title, 0);

        for (int i = 0; i < kVisibleRows && nTop + i < page.count; i++)
        {
            int const idx = nTop + i;
            int const y = kRowTop + i * kRowStep;
            bool const selected = (idx == nSel);
            int8_t const shade = ((Sin((int)totalclock << 4) >> 9) * selected) + (!selected * 31);

            overwritesprite(55, y, kMenuBlankTitleTile, shade, 2, kPalNormal);

            char value[32];
            menu_OptionValueText(page.options[idx], value, sizeof(value));
            myprintext(63, y + 8, page.options[idx].label, 0);
            myprintext(252 - MyGetStringWidth(value), y + 8, value, 0);
        }

        int const cursorY = kRowTop + (nSel - nTop) * kRowStep - 12;
        overwritesprite(35,  cursorY, kMenuCursorTile, 0, 2, kPalNormal);
        overwritesprite(233, cursorY, kMenuCursorTile, 0, 10, kPalNormal);

        videoNextPage();

        if (KB_KeyDown[sc_Escape])
        {
            PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
            KB_KeyDown[sc_Escape] = 0;
            menu_OptionsSave();
            return;
        }

        if (KB_KeyDown[sc_UpArrow] || KB_KeyDown[sc_DownArrow])
        {
            nSel += KB_KeyDown[sc_UpArrow] ? -1 : 1;
            if (nSel < 0) nSel = page.count - 1;
            if (nSel >= page.count) nSel = 0;

            if (nSel < nTop) nTop = nSel;
            if (nSel >= nTop + kVisibleRows) nTop = nSel - kVisibleRows + 1;

            PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            KB_KeyDown[sc_UpArrow] = 0;
            KB_KeyDown[sc_DownArrow] = 0;
        }

        int dir = 0;
        bool wrap = false;
        if (KB_KeyDown[sc_LeftArrow])  dir = -1;
        if (KB_KeyDown[sc_RightArrow]) dir = 1;
        if (KB_KeyDown[sc_Return] || KB_KeyDown[sc_Space]) { dir = 1; wrap = true; }

        if (dir)
        {
            MenuOption const &o = page.options[nSel];

            if (o.action)
            {
                if (wrap)
                {
                    PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                    KB_KeyDown[sc_Return] = 0;
                    KB_KeyDown[sc_Space] = 0;
                    o.action();
                }

                KB_KeyDown[sc_LeftArrow] = 0;
                KB_KeyDown[sc_RightArrow] = 0;
                continue;
            }

            int const v = clamp(o.get(), o.min, o.max);
            int nv = v + dir * o.step;

            // Enter/Space cycle through named choices; arrows stop at the ends
            if (wrap)
            {
                if (!o.names)
                    nv = v;
                else if (nv > o.max)
                    nv = o.min;
            }

            nv = clamp(nv, o.min, o.max);
            if (nv != v)
            {
                o.set(nv);
                menu_OptionsDirty = true;
                PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            }

            KB_KeyDown[sc_LeftArrow] = 0;
            KB_KeyDown[sc_RightArrow] = 0;
            KB_KeyDown[sc_Return] = 0;
            KB_KeyDown[sc_Space] = 0;
        }
    }
}

static void menu_OptionsMenu()
{
    struct HomeQuitBlock
    {
        HomeQuitBlock() { g_gameStationHomeQuitBlocked++; }
        ~HomeQuitBlock() { g_gameStationHomeQuitBlocked--; }
    } homeQuitBlock;

    for (auto const &page : kOptionPages)
        menu_BuildTitleTile(page.tile, page.title);

    int nSel = 0;

    while (1)
    {
        HandleAsync();
        menu_DoPlasma();

        overwritesprite(80, 65, waloff[kMenuOptionsTile] ? kMenuOptionsTile : kMenuBlankTitleTile, 0, 2, kPalNormal);

        for (int i = 0; i < (int)ARRAY_SIZE(kOptionPages); i++)
        {
            int8_t const shade = (Sin((int)totalclock << 4) >> 9) * (i == nSel);
            menu_DrawOptionBar(90 + i * 22, kOptionPages[i].tile, kOptionPages[i].title, shade);
        }

        int const cursorY = nSel * 22 + 78;
        overwritesprite(35,  cursorY, kMenuCursorTile, 0, 2, kPalNormal);
        overwritesprite(233, cursorY, kMenuCursorTile, 0, 10, kPalNormal);

        videoNextPage();

        if (KB_KeyDown[sc_Escape])
        {
            PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
            KB_KeyDown[sc_Escape] = 0;
            return;
        }

        if (KB_KeyDown[sc_UpArrow] || KB_KeyDown[sc_DownArrow])
        {
            int const n = (int)ARRAY_SIZE(kOptionPages);
            nSel = (nSel + (KB_KeyDown[sc_UpArrow] ? n - 1 : 1)) % n;
            PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            KB_KeyDown[sc_UpArrow] = 0;
            KB_KeyDown[sc_DownArrow] = 0;
        }

        if (KB_KeyDown[sc_Return] || KB_KeyDown[sc_Space])
        {
            PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
            KB_KeyDown[sc_Return] = 0;
            KB_KeyDown[sc_Space] = 0;
            menu_OptionsPageMenu(kOptionPages[nSel]);
        }
    }
}

#endif // PCEXHUMED_GAMESTATION_GO

int menu_Menu(int bInLevelMenus)
{
#ifdef PCEXHUMED_GAMESTATION_GO
    struct GameStationMenuScope
    {
        GameStationMenuScope() { g_gameStationMenuVisible = 1; g_gameStationMenuActive = 1; }
        ~GameStationMenuScope() { g_gameStationMenuVisible = 0; g_gameStationMenuActive = 0; }
    } gameStationMenuScope;
#endif

    GrabPalette();

    int var_1C = 0;

    videoSetViewableArea(0, 0, xdim - 1, ydim - 1);

    KB_KeyDown[sc_Escape] = 0;

    StopAllSounds();
    StopLocalSound();

    menu_ResetKeyTimer();

    KB_FlushKeyboardQueue();
    KB_ClearKeysDown();

    menu_ResetZoom();

    short ptr[kMenuMaxItems];
    memset(ptr, 1, sizeof(ptr));

    // items that are not shown at all (and take no space in the list)
    bool hidden[kMenuMaxItems] = {};

    menu_BuildOptionsTile();

#ifdef PCEXHUMED_GAMESTATION_GO
    // SAVE GAME needs a single-player level in progress with a living player
    hidden[kMenuSaveGame] = !(bInLevelMenus && !nNetPlayerCount && nTotalPlayers <= 1 && !bInDemo
                              && levelnum >= 1 && levelnum <= kMap20 && PlayerList[nLocalPlayer].nHealth > 0);
    ptr[kMenuSaveGame] = !hidden[kMenuSaveGame];
#endif

    // disable new game and load game if in multiplayer?
    if (nNetPlayerCount)
    {
        ptr[kMenuLoadGame] = 0;
        ptr[kMenuNewGame] = 0;
    }

    // denote which menu item we've currently got selected
    int nMenu = 0;

    while (1)
    {
        HandleAsync();
        OSD_DispatchQueued();

        // skip any disabled menu items so we're selecting the first active one
        while (!ptr[nMenu])
        {
            nMenu++;
            if (nMenu == kMenuMaxItems) {
                nMenu = 0;
            }
        }

        // handle the menu zoom-in
        if (zoomsize < 0x10000)
        {
            zoomsize += 4096;
            if (zoomsize >= 0x10000) {
                zoomsize = 0x10000;
            }
        }

        // menu idle timer - will play the demo file if no keys pressed after timer runs out
        if (!bInLevelMenus && (int)totalclock > keytimer) {
            return 9;
        }

        // loc_39F54:
        menu_DoPlasma();

        int y = 65 - tilesiz[kMenuNewGameTile].y / 2;
        int nMenuRow = 0; // position of the selected item among the visible ones

        // YELLOW loop - Draw the menu options (NEW GAME, TRAINING etc)
        for (int j = 0; j < kMenuMaxItems; j++)
        {
            if (hidden[j]) {
                continue;
            }

            if (j == nMenu) {
                nMenuRow = (y - (65 - tilesiz[kMenuNewGameTile].y / 2)) / 22;
            }

            int8_t shade;

            if (nMenu == j) { // currently selected menu item
                shade = Sin((int)totalclock << 4) >> 9;
            }
            else if (ptr[j]) {
                shade = 0;
            }
            else {
                shade = 25;
            }

            int const nTile = menu_GetItemTile(j);
            picanm[nTile].xofs = 0;
            picanm[nTile].yofs = 0;
            rotatesprite(160 << 16, (y + tilesiz[nTile].y) << 16, zoomsize, 0, nTile, shade, 0, 2, 0, 0, xdim, ydim);

            y += 22;
        }

        // tilesizx is 51
        // tilesizy is 33

        int markerY = (22 * nMenuRow) + 53;
        overwritesprite(62,       markerY, kMenuCursorTile, 0, 2, kPalNormal);
        overwritesprite(62 + 146, markerY, kMenuCursorTile, 0, 10, kPalNormal);

        videoNextPage();

        int l = 0; // edi

        // ORANGE loop
        for (l = 0; ; l++)
        {
            int nKey = nMenuKeys[l];
            if (!nKey) {
                break;
            }

            if (KB_KeyDown[nKey] && !hidden[l])
            {
                goto LABEL_21; // TEMP
            }
        }

        // loc_3A0A7
        while (KB_KeyDown[sc_Escape])
        {
            HandleAsync();

            PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
            KB_KeyDown[sc_Escape] = 0;

            if (bInLevelMenus)
            {
                StopAllSounds();
                PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                MySetView(nViewLeft, nViewTop, nViewRight, nViewBottom);
                return -1;
            }

            l = kMenuQuitGame;
LABEL_21:

            menu_ResetKeyTimer();

            if (l != nMenu)
            {
                PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
                KB_KeyDown[nMenuKeys[l]] = 0;
                nMenu = l;
            }
        }

        if (KB_KeyDown[sc_Space] || KB_KeyDown[sc_Return])
        {
            var_1C = 1;
        }
        else if (var_1C)
        {
            var_1C = 0;

            PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);

            switch (nMenu) // TODO - change var name?
            {
                case kMenuNewGame:
                {
                    if (nTotalPlayers > 1) {
                        menu_ResetZoom();
                        menu_ResetKeyTimer();
                        break;
                    }

                    SavePosition = menu_NewGameMenu();
                    if (SavePosition == -1) {
                        menu_ResetZoom();
                        menu_ResetKeyTimer();
                        break;
                    }

                    FadeOut(1);
                    StopAllSounds();

                    StopAllSounds();
                    PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                    MySetView(nViewLeft, nViewTop, nViewRight, nViewBottom);
                    return 1;
                }

#ifdef PCEXHUMED_GAMESTATION_GO
                case kMenuSaveGame:
                {
                    if (menu_SaveGameMenu())
                    {
                        // back into the game, same as leaving the in-game menu with Escape
                        KB_ClearKeysDown();
                        KB_FlushKeyboardQueue();
                        StopAllSounds();
                        PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                        MySetView(nViewLeft, nViewTop, nViewRight, nViewBottom);
                        return -1;
                    }

                    KB_ClearKeysDown();
                    KB_FlushKeyboardQueue();
                    menu_ResetZoom();
                    menu_ResetKeyTimer();
                    break;
                }
#endif

                case kMenuLoadGame:
                {
                    if (nTotalPlayers > 1) {
                        menu_ResetZoom();
                        menu_ResetKeyTimer();
                        break;
                    }

                    SavePosition = menu_LoadGameMenu();

                    if (SavePosition == -1) {
                        menu_ResetZoom();
                        menu_ResetKeyTimer();
                        break;
                    }

                    StopAllSounds();

                    StopAllSounds();
                    PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                    MySetView(nViewLeft, nViewTop, nViewRight, nViewBottom);
                    return 2;
                }

                case kMenuTraining:
                {
                    if (nTotalPlayers > 1) {
                        menu_ResetZoom();
                        menu_ResetKeyTimer();
                        break;
                    }

                    StopAllSounds();
                    PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                    MySetView(nViewLeft, nViewTop, nViewRight, nViewBottom);
                    return 3;
                }

#ifndef PCEXHUMED_GAMESTATION_GO
                case kMenuVolume:
                {
                    menu_AdjustVolume();
                    menu_ResetZoom();
                    menu_ResetKeyTimer();
                    break;
                }
#endif

                case kMenuOptions:
                {
#ifdef PCEXHUMED_GAMESTATION_GO
                    menu_OptionsMenu();
                    KB_ClearKeysDown();
                    KB_FlushKeyboardQueue();
#endif
                    menu_ResetZoom();
                    menu_ResetKeyTimer();
                    break;
                }

                case kMenuQuitGame:
                {
                    StopAllSounds();
                    StopAllSounds();
                    PlayLocalSound(StaticSound[kSoundSwitchFoot], 0);
                    MySetView(nViewLeft, nViewTop, nViewRight, nViewBottom);
                    return 0;
                }

                default:
                    menu_ResetZoom();
                    menu_ResetKeyTimer();
                    break;
            }
        }

        if (KB_KeyDown[sc_UpArrow])
        {
            PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            do {
                nMenu = (nMenu <= 0) ? kMenuMaxItems - 1 : nMenu - 1;
            } while (hidden[nMenu]);

            KB_KeyDown[sc_UpArrow] = 0;
            menu_ResetKeyTimer();
        }

        if (KB_KeyDown[sc_DownArrow]) // FIXME - is this down arrow? value is '5B' in disassembly
        {
            PlayLocalSound(StaticSound[kSoundSwitchWtr1], 0);
            do {
                nMenu = (nMenu >= kMenuMaxItems - 1) ? 0 : nMenu + 1;
            } while (hidden[nMenu]);

            KB_KeyDown[sc_DownArrow] = 0;
            menu_ResetKeyTimer();
        }

        // TODO - change to #defines
        if (KB_KeyDown[0x5c]) {
            KB_KeyDown[0x5c] = 0;
        }

        if (KB_KeyDown[0x5d]) {
            KB_KeyDown[0x5d] = 0;
        }
    }

    return 0;// todo
}

#define kMaxCinemaPals	16
const char *cinpalfname[kMaxCinemaPals] = {
    "3454.pal",
    "3452.pal",
    "3449.pal",
    "3445.pal",
    "set.pal",
    "3448.pal",
    "3446.pal",
    "hsc1.pal",
    "2972.pal",
    "2973.pal",
    "2974.pal",
    "2975.pal",
    "2976.pal",
    "heli.pal",
    "2978.pal",
    "terror.pal"
};

int linecount;
int nextclock;
short nHeight;
short nCrawlY;
short cinematile;


// TODO - moveme
int LoadCinemaPalette(int nPal)
{
    nPal--;

    if (nPal < 0 || nPal >= kMaxCinemaPals) {
        return -2;
    }

    // original code strcpy'd into a buffer first...

    int hFile = kopen4loadfrommod(cinpalfname[nPal], 0);
    if (hFile < 0) {
        return -2;
    }

    kread(hFile, cinemapal, sizeof(cinemapal));

    for (auto &c : cinemapal)
        c <<= 2;

    kclose(hFile);

    return nPal;
}

//int IncrementCinemaFadeIn()
//{
//    dest = cinemapal;
//    cur = curpal;
//
//    int ebx = 0;
//
//    for (int i = 0; i < 768; i++)
//    {
//        ebx++;
//
//        if (*cur < *dest)
//        {
//            (*cur)++;
//        }
//        else if (*cur == *dest)
//        {
//            ebx--;
//        }
//        else
//        {
//            (*cur)--;
//        }
//
//        cur++;
//        dest++;
//    }
//
//    MySetPalette(curpal);
//    return ebx;
//}

void CinemaFadeIn()
{
    BlackOut();

    paletteSetColorTable(ANIMPAL, cinemapal);
    videoSetPalette(0, ANIMPAL, 2+8);

#ifdef USE_OPENGL
    if (videoGetRenderMode() >= REND_POLYMOST)
    {
        videoNextPage();
        return;
    }
#endif

    int val;

    do
    {
        val = DoFadeIn();
        WaitTicks(2);

        // need to page flip in each iteration of the loop for non DOS version
        videoNextPage();

    } while (val > 0);
}

void ComputeCinemaText(int nLine)
{
    linecount = 0;

    while (1)
    {
        if (!strcmp(gString[linecount + nLine], "END")) {
            break;
        }

        int nWidth = MyGetStringWidth(gString[linecount + nLine]);
        nLeft[linecount] = 160 - nWidth / 2;

        linecount++;
    }

    nCrawlY = 199;
    nHeight = linecount * 10;

    ClearAllKeys();
}

void ReadyCinemaText(uint16_t nVal)
{
    line = FindGString("CINEMAS");
    if (line < 0) {
        return;
    }

    while (nVal)
    {
        while (strcmp(gString[line], "END")) {
            line++;
        }

        line++;
        nVal--;
    }

    ComputeCinemaText(line);
}

bool AdvanceCinemaText()
{
    bool bDoText = nHeight + nCrawlY > 0;

    if (bDoText || CDplaying())
    {
        nextclock = (int)totalclock + 15; // NOTE: Value was 14 in original code but seems a touch too fast now

        if (bDoText)
        {
            short y = nCrawlY;
            int i = 0;

            while (i < linecount && y <= 199)
            {
                if (y >= -10) {
                    myprintext(nLeft[i], y, gString[line + i], 0);
                }

                i++;
                y += 10;
            }

            nCrawlY--;
        }

        while (1)
        {
            HandleAsync();

            if (KB_KeyDown[sc_Escape] || KB_KeyDown[sc_Return] || KB_KeyDown[sc_Space]) {
                break;
            }

            if (nextclock <= (int)totalclock) {
                return true;
            }
        }
    }

    return false;
}

void DoCinemaText(short nVal)
{
    ReadyCinemaText(nVal);

    bool bContinue = true;

    while (bContinue)
    {
        overwritesprite(0, 0, cinematile, 0, 2, kPalNormal);

        bContinue = AdvanceCinemaText();

        WaitVBL();
        videoNextPage();
    }
}

void GoToTheCinema(int nVal)
{
    UnMaskStatus();

    switch (nVal - 1)
    {
        default:
            return;

        case 0:
        {
            LoadCinemaPalette(1);
            cinematile = 3454;
            break;
        }

        case 1:
        {
            LoadCinemaPalette(2);
            cinematile = 3452;
            break;
        }

        case 2:
        {
            LoadCinemaPalette(3);
            cinematile = 3449;
            break;
        }

        case 3:
        {
            LoadCinemaPalette(4);
            cinematile = 3445;
            break;
        }

        case 4:
        {
            LoadCinemaPalette(5);
            cinematile = 3451;
            break;
        }

        case 5:
        {
            LoadCinemaPalette(6);
            cinematile = 3448;
            break;
        }

        case 6:
        {
            LoadCinemaPalette(7);
            cinematile = 3446;
            break;
        }
    }

    if (ISDEMOVER) {
        if (!waloff[cinematile]) {
            tileCreate(cinematile, 320, 200);
        }
    }

    FadeOut(kFalse);
    StopAllSounds();
    NoClip();

    overwritesprite(0, 0, kMovieTile, 100, 2, kPalNormal);
    videoNextPage();

//	int386(16, (const union REGS *)&val, (union REGS *)&val)

    overwritesprite(0, 0, cinematile, 0, 2, kPalNormal);
    videoNextPage();

    CinemaFadeIn();
    ClearAllKeys();

    int ebx = -1;
    int edx = -1;

    switch (nVal - 1)
    {
        default:
            WaitAnyKey(10);
            break;

        case 0:
            ebx = 4;
            edx = ebx;
            break;

        case 1:
            ebx = 0;
            break;

        case 2:
            ebx = 2;
            edx = ebx;
            break;

        case 3:
            ebx = 7;
            break;

        case 4:
            ebx = 3;
            edx = ebx;
            break;

        case 5:
            ebx = 8;
            edx = ebx;
            break;

        case 6:
            ebx = 6;
            edx = ebx;
            break;
    }

    if (ebx != -1)
    {
        if (edx != -1)
        {
            if (CDplaying()) {
                fadecdaudio();
            }

            playCDtrack(edx + 2, false);
        }

        DoCinemaText(ebx);
    }

    FadeOut(kTrue);

    overwritesprite(0, 0, kMovieTile, 100, 2, kPalNormal);
    videoNextPage();

    GrabPalette();
    Clip();

    // quit the game if we've finished the last level and displayed the advert text
    if (ISDEMOVER && ((EXHUMED && nVal == 2) || nVal == 3)) {
        ExitGame();
    }
}


short nBeforeScene[] = { 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0 };


void CheckBeforeScene(int nLevel)
{
    if (nLevel == kMap20)
    {
        DoLastLevelCinema();
        return;
    }

    short nScene = nBeforeScene[nLevel];

    if (nScene)
    {
        if (!nCinemaSeen[nScene])
        {
            GoToTheCinema(nScene);
            nCinemaSeen[nScene] = 1;
        }
    }
}

int showmap(short nLevel, short nLevelNew, short nLevelBest)
{
    FadeOut(0);
    EraseScreen(overscanindex);
    GrabPalette();
    BlackOut();

    if (nLevelNew != 11) {
        CheckBeforeScene(nLevelNew);
    }

    int selectedLevel = menu_DrawTheMap(nLevel, nLevelNew, nLevelBest);
    if (selectedLevel == 11) {
        CheckBeforeScene(selectedLevel);
    }

    return selectedLevel;
}

void DoAfterCinemaScene(int nLevel)
{
    short nAfterScene[] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 7, 0, 0, 0, 0, 6 };

    if (nAfterScene[nLevel]) {
        GoToTheCinema(nAfterScene[nLevel]);
    }
}

void DoFailedFinalScene()
{
    videoSetViewableArea(0, 0, xdim - 1, ydim - 1);

    if (CDplaying()) {
        fadecdaudio();
    }

    playCDtrack(9, false);
    FadeToWhite();

    GoToTheCinema(4);
}

int FindGString(const char *str)
{
    int i = 0;

    while (1)
    {
        if (!strcmp(gString[i], str))
            return i + 1;

        if (!strcmp(gString[i], "EOF"))
            break;

        i++;
    }

    return -1;
}

uint8_t CheckForEscape()
{
    if (!KB_KeyWaiting() || (KB_GetCh() != 27)) {
        return kFalse;
    }

    return kTrue;
}

void DoStatic(int a, int b)
{
    RandomLong(); // nothing done with the result of this?

    tileLoad(kTileLoboLaptop);

    int v2 = 160 - a / 2;
    int v4 = 81  - b / 2;

    int var_18 = v2 + a;
    int v5 = v4 + b;

    uint8_t *pTile = (uint8_t*)(waloff[kTileLoboLaptop] + (200 * v2)) + v4;

    tileInvalidate(kTileLoboLaptop, -1, -1);

    while (v2 < var_18)
    {
        uint8_t *pStart = pTile;
        pTile += 200;

        int v7 = v4;

        while (v7 < v5)
        {
            *pStart = RandomBit() * 16;

            v7++;
            pStart++;
        }
        v2++;
    }

    overwritesprite(0, 0, kTileLoboLaptop, 0, 2, kPalNormal);
    videoNextPage();
}

void DoLastLevelCinema()
{
    FadeOut(0);
    UnMaskStatus();

    videoSetViewableArea(0, 0, xdim - 1, ydim - 1);

    EraseScreen(-1);
    RestorePalette();

    int nString = FindGString("LASTLEVEL");

    PlayLocalSound(StaticSound[kSoundScorpionZap], 0);

    tileLoad(kTileLoboLaptop);

    int var_24 = 16;
    int var_28 = 12;

    int nEndTime = (int)totalclock + 240;

    while (KB_KeyWaiting()) {
        KB_GetCh();
    }

    while (nEndTime > (int)totalclock)
    {
        HandleAsync();

        if (var_24 >= 116)
        {
            if (var_28 < 192)
                var_28 += 20;
        }
        else
        {
            var_24 += 20;
        }

        DoStatic(var_28, var_24);

        // WaitVBL();
        int time = (int)totalclock + 4;
        while ((int)totalclock < time) {
            HandleAsync();
        }
    }

//	loadtilelockmode = 1;
    tileLoad(kTileLoboLaptop);
//	loadtilelockmode = 0;

    // loc_3AD75

    do
    {  
    LABEL_11:

        HandleAsync();

        if (strlen(gString[nString]) == 0)
            break;

        int esi = nString;

        tileLoad(kTileLoboLaptop);

        while (strlen(gString[esi]) != 0)
            esi++;

        int ebp = esi;

        ebp -= nString;
        ebp <<= 2;
        ebp = 81 - ebp;

        int var_1C = esi - nString;

        // loc_3ADD7
        while (1)
        {
            HandleAsync();

            if (strlen(gString[nString]) == 0)
                break;

            int xPos = 70;

            const char *nChar = gString[nString];

            nString++;

            while (*nChar)
            {
                HandleAsync();

                if (*nChar != ' ') {
                    PlayLocalSound(StaticSound[kSoundPotPc1], 0);
                }

                xPos += CopyCharToBitmap(*nChar, kTileLoboLaptop, xPos, ebp);
                nChar++;

                overwritesprite(0, 0, kTileLoboLaptop, 0, 2, kPalNormal);
                videoNextPage();

                // WaitVBL();
                int time = (int)totalclock + 4;
                while ((int)totalclock < time) {
                    HandleAsync();
                }

                if (CheckForEscape())
                    goto LABEL_28;
            }

            ebp += 8;
        }

        nString++;

        KB_FlushKeyboardQueue();
        KB_ClearKeysDown();

        int v11 = (kTimerTicks * (var_1C + 2)) + (int)totalclock;

        do
        {
            HandleAsync();

            if (v11 <= (int)totalclock)
                goto LABEL_11;
        } while (!KB_KeyWaiting());
    }
    while (KB_GetCh() != 27);

LABEL_28:
    PlayLocalSound(StaticSound[kSoundScorpionZap], 0);

    nEndTime = (int)totalclock + 240;

    while (nEndTime > (int)totalclock)
    {
        HandleAsync();

        DoStatic(var_28, var_24);

        // WaitVBL();
        int time = (int)totalclock + 4;
        while ((int)totalclock < time) {
            HandleAsync();
        }

        if (var_28 > 20) {
            var_28 -= 20;
            continue;
        }

        if (var_24 > 20) {
            var_24 -= 20;
            continue;
        }

        break;
    }

    EraseScreen(-1);
    tileLoad(kTileLoboLaptop);
// FIXME - Revert this when fixing fades    FadeOut(0);
    MySetView(nViewLeft, nViewTop, nViewRight, nViewBottom);
    MaskStatus();
}
