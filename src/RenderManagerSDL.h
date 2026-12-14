/*=============================================================================
Blobby Volley 2
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/

#pragma once

#include <SDL.h>
#include <vector>

#include "RenderManager.h"
#include "Global.h"

/*! \class RenderManagerSDL
	\brief Render Manager on top of SDL
	\details This render manager uses SDL for all drawing operations. This means it is
			highly portable, but somewhat slow (e.g. when doing morphing blobs).
*/
class RenderManagerSDL : public RenderManager
{
	public:
		RenderManagerSDL();
		~RenderManagerSDL();

		void init(int xResolution, int yResolution, bool fullscreen) override;
		void refresh() override;

		bool setBackground(const std::string& filename) override;
		void setBlobColor(int player, Color color) override;
		void showShadow(bool shadow) override;

		void drawText(const std::string& text, Vector2 position, unsigned int flags = TF_NORMAL) override;
		void drawImage(const std::string& filename, Vector2 position, Vector2 size) override;
		void drawOverlay(float opacity, Vector2 pos1, Vector2 pos2, Color col) override;
		void drawBlob(const Vector2& pos, const Color& col) override;
		void drawParticle(const Vector2& pos, int player) override;
		void drawGame(const DuelMatchState& gameState) override;

	private:
		struct DynamicColoredTexture
		{
			// constructors
			// start surface is expected to have color 0xffffff
			DynamicColoredTexture() : mSDLsf(nullptr), mColor(255, 255, 255) {};
			explicit DynamicColoredTexture(SDL_Texture* sf) : mSDLsf(sf), mColor(255, 255, 255) {};

			DynamicColoredTexture(SDL_Texture* sf, Color c) : mSDLsf(sf), mColor(c) {};

			SDL_Texture* mSDLsf;
			Color mColor;
		};


		SDL_Texture* mBackground;
		SDL_Texture* mBallShadow;
		SDL_Texture* mMarker[2];

		std::vector<SDL_Texture*> mBall;
		std::vector<SDL_Surface*> mStandardBlob;
		std::vector<SDL_Surface*> mStandardBlobShadow;
		SDL_Surface* mStandardBlobBlood;
		std::vector<DynamicColoredTexture> mLeftBlob;
		std::vector<DynamicColoredTexture> mLeftBlobShadow;
		DynamicColoredTexture mLeftBlobBlood;

		std::vector<DynamicColoredTexture> mRightBlob;
		std::vector<DynamicColoredTexture> mRightBlobShadow;
		DynamicColoredTexture mRightBlobBlood;

		std::vector<SDL_Texture*> mFont;
		std::vector<SDL_Texture*> mHighlightFont;

		SDL_Texture* mOverlayTexture = nullptr;

		SDL_Renderer* mRenderer = nullptr;

		bool mShowShadow;

		// Store color for caching
		Color mBlobColor[MAX_PLAYERS];
		std::vector<Vector2> mDashTrail[MAX_PLAYERS];   // dash trail of the classic game

		// Rendertarget to make windowmode resizeable
		SDL_Texture* mRenderTarget = nullptr;

		// colors a surface
		// the returned SDL_Surface* is already converted into DisplayFormat
		SDL_Surface* colorSurface(SDL_Surface *surface, Color color);

		void drawTextImpl(const std::string& text, Vector2 position, unsigned int flags);
		void colorizeBlobs(int player, int frame);

		// court drawing for any length / more blobs
	public:
		void drawCourt(const CourtView& view, const SDL_Rect* dest = nullptr) override;
	private:
		SDL_Texture* blobTexture(int set, int frame, const Color& color, bool shadow);
		struct ColoredSet { SDL_Texture* tex[5] = {}; SDL_Texture* shadow[5] = {}; Color col[5]; Color shadowCol[5]; };
		ColoredSet mCourtBlob[4];
		SDL_Texture* mWorld = nullptr;
		// wide version of the background for long courts (backgrounds/<name>-wide.bmp), loaded when needed
		std::string mBackgroundName = "backgrounds/strand2.bmp";
		SDL_Texture* mWideBackground = nullptr;
		bool mWideTried = false;
		SDL_Texture* wideBackground();
		void drawCourtLines(int W, int oy);
		int mWorldW = 0, mWorldH = 0;

		// --- effects of the blob powers (team/Power.h)
		struct Particle
		{
			Vector2 pos, vel;
			float life = 0, maxLife = 1, size = 8, grow = 0, gravity = 0;
			Color col;
			bool additive = false;
		};
		struct Ring { Vector2 pos; float age = 0, maxAge = 20, radius = 40; Color col; bool flat = false; };
		struct FxChannel
		{
			std::vector<Particle> parts;
			std::vector<Ring> rings;
			std::vector<Vector2> ballTrail;
			int trailFrames = 0;     // frames the smash trail is still drawn
			int shake = 0;           // frames of shaking left
			float shakeAmount = 0;
			float flash = 0;         // white flash over the court, 0..1
			uint8_t lastFx[4] = {0, 0, 0, 0};
			uint8_t lastAge[4] = {255, 255, 255, 255};
			unsigned tick = 0;
		};
		std::map<int, FxChannel> mFx;
		SDL_Texture* mGlow = nullptr;   // soft white dot, drawn tinted (added or blended)
		SDL_Texture* glow();
		void spawnPowerFx(FxChannel& fx, const CourtView& v);
		void drawGlow(const Vector2& at, float size, const Color& col, float alpha, bool additive);
		void drawRing(const Vector2& at, float rx, float ry, const Color& col, float alpha, int thick);
		void drawBolt(const Vector2& from, const Vector2& to, const Color& col);
		static SDL_Rect powerBlobRect(const Vector2& pos, float sx, float sy);

#if !BLOBBY_FEATURE_HAS_BACKBUTTON
		SDL_Texture* mBackFlag;
#endif
};

