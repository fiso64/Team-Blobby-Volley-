// made by tools/titlegen.py: the main menu's title (data/gfx/title3d.bmp)
#pragma once

struct TitlePiece
{
	const char* name;
	int frontX, sideX, y, w, h;           // its front and silhouette in the picture (TITLE_SCALE)
	float x, cy;                          // its middle in the title (1x, from the title's middle)
	int glowX, glowY, glowW, glowH;       // its glow (TITLE_SCALE / TITLE_GLOW_DOWN), the same middle
	float ballX, ballY, ballR;            // the ball in place of a letter (1x, from its middle; r 0: none)
};

const int TITLE_SCALE = 2;
const int TITLE_GLOW_DOWN = 4;
const int TITLE_PIECES = 3;   // BLOBBY, VOLLEY, TEAM
const TitlePiece TITLE_PIECE[TITLE_PIECES] = {
	{"Blobby", 0, 682, 0, 678, 300, -76.7f, -66.1f, 0, 719, 221, 127, 0.0f, 0.0f, 0.0f},
	{"Volley", 0, 554, 302, 550, 298, 77.9f, 63.1f, 223, 719, 189, 126, -52.4f, -8.3f, 26.9f},
	{"TEAM", 0, 372, 602, 368, 115, -222.0f, -147.0f, 414, 719, 144, 80, 0.0f, 0.0f, 0.0f},
};
