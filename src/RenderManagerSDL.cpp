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

/* header include */
#include "MatchSettings.h"
#include "RenderManagerSDL.h"

/* includes */
#include "FileExceptions.h"
#include "DuelMatchState.h"

/* implementation */
SDL_Surface* RenderManagerSDL::colorSurface(SDL_Surface *surface, Color color)
{
	// Create new surface
	SDL_Surface *newSurface = SDL_ConvertSurfaceFormat(surface, SDL_PIXELFORMAT_ABGR8888, 0);

	SDL_LockSurface(newSurface);

	Uint32* surface_pixels = (Uint32*)newSurface->pixels;

	for (int p = 0; p < newSurface->w * newSurface->h; ++p)
	{
		SDL_Color pixel;
		SDL_GetRGBA(surface_pixels[p], newSurface->format, &pixel.r, &pixel.g, &pixel.b, &pixel.a);

		const bool color_key = !(pixel.r | pixel.g | pixel.b);

		if(!color_key)
		{
			int rr = (int(pixel.r) * int(color.r)) >> 8;
			int rg = (int(pixel.g) * int(color.g)) >> 8;
			int rb = (int(pixel.b) * int(color.b)) >> 8;
			int fak = int(pixel.r) * 5 - 4 * 256 - 138;

			auto clamp = [fak](int value) {
				// Bright pixels in the original image should remain bright!
				if (fak > 0)
					value += fak;
				// This is clamped to 1 because dark colors may would be
				// color-keyed otherwise
				return std::max(1, std::min(value, 255));
			};

			surface_pixels[p] = SDL_MapRGBA(newSurface->format, clamp(rr), clamp(rg), clamp(rb), pixel.a);
		}


	}
	SDL_UnlockSurface(newSurface);

	// Use a black color-key
	SDL_SetColorKey(newSurface, SDL_TRUE, SDL_MapRGB(newSurface->format, 0, 0, 0));

	return newSurface;
}

RenderManagerSDL::RenderManagerSDL() = default;

std::unique_ptr<RenderManager> RenderManager::createRenderManagerSDL()
{
	return std::unique_ptr<RenderManager>{new RenderManagerSDL()};
}

void RenderManagerSDL::init(int xResolution, int yResolution, bool fullscreen)
{
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

	// Set modesetting
	Uint32 screenFlags = 0;
#ifdef __SWITCH__
	screenFlags |= SDL_WINDOW_FULLSCREEN;
#else
	if (fullscreen)
	{
		screenFlags |= SDL_WINDOW_FULLSCREEN;
	}
	else
	{
		screenFlags |= SDL_WINDOW_RESIZABLE;
	}
#endif
	// Create window
	mWindow = SDL_CreateWindow(AppTitle,
		SDL_WINDOWPOS_UNDEFINED,
		SDL_WINDOWPOS_UNDEFINED,
		xResolution, yResolution,
		screenFlags);

#ifndef __SWITCH__
	// Set icon
	SDL_Surface* icon = loadSurface("Icon.bmp");
	SDL_SetColorKey(icon, SDL_TRUE,
			SDL_MapRGB(icon->format, 0, 0, 0));
	SDL_SetWindowIcon(mWindow, icon);
	SDL_FreeSurface(icon);
#endif

	// Create renderer to draw in window
#ifdef __SWITCH__
	mRenderer = SDL_CreateRenderer(mWindow, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
#else
	mRenderer = SDL_CreateRenderer(mWindow, -1, 0);
#endif

	// Hide mousecursor
	SDL_ShowCursor(0);

	// Create rendertarget to make window resizeable
	mRenderTarget = SDL_CreateTexture(mRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, xResolution, yResolution);

	// Load all textures and surfaces to render the game
	SDL_Surface* tmpSurface;

	// Create a 1x1 black surface which will be scaled to draw an overlay
	tmpSurface = SDL_CreateRGBSurface(0, 1, 1, 32,
			0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
	// Because of SDL bug we can't check at the moment if color mod is available... no risk no fun ;)
	SDL_FillRect(tmpSurface, nullptr, SDL_MapRGB(tmpSurface->format, 255, 255, 255));
	mOverlayTexture = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
	SDL_FreeSurface(tmpSurface);

	// Create marker texture for mouse and ball
	tmpSurface = SDL_CreateRGBSurface(0, 5, 5, 32,
			0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
	SDL_FillRect(tmpSurface, nullptr, SDL_MapRGB(tmpSurface->format, 255, 255, 255));
	mMarker[0] = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
	SDL_FillRect(tmpSurface, nullptr, SDL_MapRGB(tmpSurface->format, 0, 0, 0));
	mMarker[1] = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
	SDL_FreeSurface(tmpSurface);

	// Load background
	tmpSurface = loadSurface("backgrounds/strand2.bmp");
	mBackground = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
	BufferedImage* bgImage = new BufferedImage;
	bgImage->w = tmpSurface->w;
	bgImage->h = tmpSurface->h;
	bgImage->sdlImage = mBackground;
	SDL_FreeSurface(tmpSurface);
	mImageMap["background"] = bgImage;

	// Load ball
	for (int i = 1; i <= 16; ++i)
	{
		char filename[64];
		sprintf(filename, "gfx/ball%02d.bmp", i);
		tmpSurface = loadSurface(filename);
		SDL_SetColorKey(tmpSurface, SDL_TRUE,
				SDL_MapRGB(tmpSurface->format, 0, 0, 0));

		SDL_Texture *ballTexture = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
		SDL_FreeSurface(tmpSurface);
		mBall.push_back(ballTexture);
	}

	// Load ball shadow
	tmpSurface = loadSurface("gfx/schball.bmp");
	SDL_SetColorKey(tmpSurface, SDL_TRUE,
			SDL_MapRGB(tmpSurface->format, 0, 0, 0));

	SDL_SetSurfaceAlphaMod(tmpSurface, 127);
	mBallShadow = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
	SDL_FreeSurface(tmpSurface);

	// Load blobby and shadows surface
	// Load streamed textures for coloring
	for (int i = 1; i <= 5; ++i)
	{
		// Load blobby surface
		char filename[64];
		sprintf(filename, "gfx/blobbym%d.bmp", i);
		SDL_Surface* blobImage = loadSurface(filename);
		SDL_Surface* formattedBlobImage = SDL_ConvertSurfaceFormat(blobImage, SDL_PIXELFORMAT_ABGR8888, 0);
		SDL_FreeSurface(blobImage);

		SDL_SetColorKey(formattedBlobImage, SDL_TRUE,
				SDL_MapRGB(formattedBlobImage->format, 0, 0, 0));
		for(int j = 0; j < formattedBlobImage->w * formattedBlobImage->h; j++)
		{
			SDL_Color* pixel = &(((SDL_Color*)formattedBlobImage->pixels)[j]);
			if (!(pixel->r | pixel->g | pixel->b))
			{
				pixel->a = 0;
			}
		}

		mStandardBlob.push_back(formattedBlobImage);

		// Load blobby shadow surface
		sprintf(filename, "gfx/sch1%d.bmp", i);
		SDL_Surface* blobShadow = loadSurface(filename);
		SDL_Surface* formatedBlobShadowImage = SDL_ConvertSurfaceFormat(blobShadow, SDL_PIXELFORMAT_ABGR8888, 0);
		SDL_FreeSurface(blobShadow);

		SDL_SetSurfaceAlphaMod(formatedBlobShadowImage, 127);
		SDL_SetColorKey(formatedBlobShadowImage, SDL_TRUE, SDL_MapRGB(formatedBlobShadowImage->format, 0, 0, 0));
		for(int j = 0; j < formatedBlobShadowImage->w * formatedBlobShadowImage->h; j++)
		{
			SDL_Color* pixel = &(((SDL_Color*)formatedBlobShadowImage->pixels)[j]);
			if (!(pixel->r | pixel->g | pixel->b))
			{
				pixel->a = 0;
			} else {
				pixel->a = 127;
			}
		}

		mStandardBlobShadow.push_back(formatedBlobShadowImage);

		// Prepare blobby textures
		SDL_Texture* leftBlobTex = SDL_CreateTexture(mRenderer,
				SDL_PIXELFORMAT_ABGR8888,
				SDL_TEXTUREACCESS_STREAMING,
				formattedBlobImage->w, formattedBlobImage->h);
		SDL_SetTextureBlendMode(leftBlobTex, SDL_BLENDMODE_BLEND);
		SDL_UpdateTexture(leftBlobTex, nullptr, formattedBlobImage->pixels, formattedBlobImage->pitch);

		mLeftBlob.emplace_back(
				leftBlobTex,
				Color(255, 255, 255));

		SDL_Texture* rightBlobTex = SDL_CreateTexture(mRenderer,
				SDL_PIXELFORMAT_ABGR8888,
				SDL_TEXTUREACCESS_STREAMING,
				formattedBlobImage->w, formattedBlobImage->h);
		SDL_SetTextureBlendMode(rightBlobTex, SDL_BLENDMODE_BLEND);
		SDL_UpdateTexture(rightBlobTex, nullptr, formattedBlobImage->pixels, formattedBlobImage->pitch);

		mRightBlob.emplace_back(
				rightBlobTex,
				Color(255, 255, 255));

		// Prepare blobby shadow textures
		SDL_Texture* leftBlobShadowTex = SDL_CreateTexture(mRenderer,
				SDL_PIXELFORMAT_ABGR8888,
				SDL_TEXTUREACCESS_STREAMING,
				formatedBlobShadowImage->w, formatedBlobShadowImage->h);
		SDL_SetTextureBlendMode(leftBlobShadowTex, SDL_BLENDMODE_BLEND);
		mLeftBlobShadow.emplace_back(
				leftBlobShadowTex,
				Color(255, 255, 255));
		SDL_UpdateTexture(leftBlobShadowTex, nullptr, formatedBlobShadowImage->pixels, formatedBlobShadowImage->pitch);

		SDL_Texture* rightBlobShadowTex = SDL_CreateTexture(mRenderer,
				SDL_PIXELFORMAT_ABGR8888,
				SDL_TEXTUREACCESS_STREAMING,
				formatedBlobShadowImage->w, formatedBlobShadowImage->h);
		SDL_SetTextureBlendMode(rightBlobShadowTex, SDL_BLENDMODE_BLEND);
		mRightBlobShadow.emplace_back(
				rightBlobShadowTex,
				Color(255, 255, 255));
		SDL_UpdateTexture(rightBlobShadowTex, nullptr, formatedBlobShadowImage->pixels, formatedBlobShadowImage->pitch);

		// Load specific icon to cancel a game
#if !BLOBBY_FEATURE_HAS_BACKBUTTON
		tmpSurface = loadSurface("gfx/flag.bmp");
		SDL_SetColorKey(tmpSurface, SDL_TRUE, SDL_MapRGB(tmpSurface->format, 0, 0, 0));
		mBackFlag = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
		SDL_FreeSurface(tmpSurface);
#endif
	}

	// Load font
	for (int i = 0; i <= 58; ++i)
	{
		char filename[64];
		sprintf(filename, "gfx/font%02d.bmp", i);
		SDL_Surface* tempFont = loadSurface(filename);

		SDL_SetColorKey(tempFont, SDL_TRUE, SDL_MapRGB(tempFont->format, 0, 0, 0));
		mFont.push_back(SDL_CreateTextureFromSurface(mRenderer, tempFont));
		SDL_Surface* tempFont2 = highlightSurface(tempFont, 60);
		mHighlightFont.push_back(SDL_CreateTextureFromSurface(mRenderer, tempFont2));
		SDL_FreeSurface(tempFont);
		SDL_FreeSurface(tempFont2);
	}

	// Load blood surface
	SDL_Surface* blobStandardBlood = loadSurface("gfx/blood.bmp");
	SDL_Surface* formatedBlobStandardBlood = SDL_ConvertSurfaceFormat(blobStandardBlood, SDL_PIXELFORMAT_ABGR8888, 0);
	SDL_FreeSurface(blobStandardBlood);

	SDL_SetColorKey(formatedBlobStandardBlood, SDL_TRUE, SDL_MapRGB(formatedBlobStandardBlood->format, 0, 0, 0));
	for(int j = 0; j < formatedBlobStandardBlood->w * formatedBlobStandardBlood->h; j++)
	{
		SDL_Color* pixel = &(((SDL_Color*)formatedBlobStandardBlood->pixels)[j]);
		if (!(pixel->r | pixel->g | pixel->b))
		{
			pixel->a = 0;
		} else {
			pixel->a = 255;
		}
	}

	mStandardBlobBlood = formatedBlobStandardBlood;

	// Create streamed textures for blood
	SDL_Texture* leftBlobBlood = SDL_CreateTexture(mRenderer,
			SDL_PIXELFORMAT_ABGR8888,
			SDL_TEXTUREACCESS_STREAMING,
			formatedBlobStandardBlood->w, formatedBlobStandardBlood->h);
	SDL_SetTextureBlendMode(leftBlobBlood, SDL_BLENDMODE_BLEND);
	mLeftBlobBlood = DynamicColoredTexture(
			leftBlobBlood,
			Color(255, 0, 0));
	SDL_UpdateTexture(leftBlobBlood, nullptr, formatedBlobStandardBlood->pixels, formatedBlobStandardBlood->pitch);

	SDL_Texture* rightBlobBlood = SDL_CreateTexture(mRenderer,
			SDL_PIXELFORMAT_ABGR8888,
			SDL_TEXTUREACCESS_STREAMING,
			formatedBlobStandardBlood->w, formatedBlobStandardBlood->h);
	SDL_SetTextureBlendMode(rightBlobBlood, SDL_BLENDMODE_BLEND);
	mRightBlobBlood = DynamicColoredTexture(
			rightBlobBlood,
			Color(255, 0, 0));
	SDL_UpdateTexture(rightBlobBlood, nullptr, formatedBlobStandardBlood->pixels, formatedBlobStandardBlood->pitch);

SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
}

RenderManagerSDL::~RenderManagerSDL()
{
	SDL_DestroyTexture(mOverlayTexture);
	SDL_DestroyTexture(mRenderTarget);

	for(auto& i : mMarker) {
		SDL_DestroyTexture(i);
	}

	for(auto& i : mBall)
		SDL_DestroyTexture(i);

	SDL_DestroyTexture(mBallShadow);

	for (unsigned int i = 0; i < mStandardBlob.size(); ++i)
	{
		SDL_FreeSurface(mStandardBlob[i]);
		SDL_FreeSurface(mStandardBlobShadow[i]);
		SDL_DestroyTexture(mLeftBlob[i].mSDLsf);
		SDL_DestroyTexture(mLeftBlobShadow[i].mSDLsf);
		SDL_DestroyTexture(mRightBlob[i].mSDLsf);
		SDL_DestroyTexture(mRightBlobShadow[i].mSDLsf);
	}

	SDL_FreeSurface(mStandardBlobBlood);
	SDL_DestroyTexture(mLeftBlobBlood.mSDLsf);
	SDL_DestroyTexture(mRightBlobBlood.mSDLsf);

	for (unsigned int i = 0; i < mFont.size(); ++i)
	{
		SDL_DestroyTexture(mFont[i]);
		SDL_DestroyTexture(mHighlightFont[i]);
	}

	for(const auto& image : mImageMap) {
		SDL_DestroyTexture(image.second->sdlImage);
		delete image.second;
	}

#if !BLOBBY_FEATURE_HAS_BACKBUTTON
	SDL_DestroyTexture(mBackFlag);
#endif

	SDL_DestroyRenderer(mRenderer);
	SDL_DestroyWindow(mWindow);
}

bool RenderManagerSDL::setBackground(const std::string& filename)
{
	try
	{
		SDL_Surface *tempBackgroundSurface = loadSurface(filename);
		SDL_Texture *tempBackgroundTexture = SDL_CreateTextureFromSurface(mRenderer, tempBackgroundSurface);
		BufferedImage* oldBackground = mImageMap["background"];
		SDL_DestroyTexture(oldBackground->sdlImage);
		delete oldBackground;

		BufferedImage* newImage = new BufferedImage;
		newImage->w = tempBackgroundSurface->w;
		newImage->h = tempBackgroundSurface->h;
		newImage->sdlImage = tempBackgroundTexture;
		SDL_FreeSurface(tempBackgroundSurface);
		mBackground = newImage->sdlImage;
		mImageMap["background"] = newImage;
		mBackgroundName = filename;
		if (mWideBackground)
			SDL_DestroyTexture(mWideBackground);
		mWideBackground = nullptr;
		mWideTried = false;
	}
	catch (const FileLoadException&)
	{
		return false;
	}
	return true;
}

void RenderManagerSDL::setBlobColor(int player, Color color)
{
	if (color != mBlobColor[player]) {
		mBlobColor[player] = color;
	} else {
		return;
	}

	DynamicColoredTexture* handledBlobBlood;

	if (player == LEFT_PLAYER)
	{
		handledBlobBlood = &mLeftBlobBlood;
	}
	if (player == RIGHT_PLAYER)
	{
		handledBlobBlood = &mRightBlobBlood;
	}

	SDL_Surface* tempSurface = colorSurface(mStandardBlobBlood, mBlobColor[player]);
	SDL_UpdateTexture(handledBlobBlood->mSDLsf, nullptr, tempSurface->pixels, tempSurface->pitch);
	SDL_FreeSurface(tempSurface);
}


void RenderManagerSDL::colorizeBlobs(int player, int frame)
{
	std::vector<DynamicColoredTexture> *handledBlob = nullptr;
	std::vector<DynamicColoredTexture> *handledBlobShadow = nullptr;

	if (player == LEFT_PLAYER)
	{
		handledBlob = &mLeftBlob;
		handledBlobShadow = &mLeftBlobShadow;
	}
	if (player == RIGHT_PLAYER)
	{
		handledBlob = &mRightBlob;
		handledBlobShadow = &mRightBlobShadow;
	}

	if( (*handledBlob)[frame].mColor != mBlobColor[player])
	{
		SDL_Surface* tempSurface = colorSurface(mStandardBlob[frame], mBlobColor[player]);
		SDL_UpdateTexture((*handledBlob)[frame].mSDLsf, nullptr, tempSurface->pixels, tempSurface->pitch);
		SDL_FreeSurface(tempSurface);

		SDL_Surface* tempSurface2 = colorSurface(mStandardBlobShadow[frame], mBlobColor[player]);
		SDL_UpdateTexture((*handledBlobShadow)[frame].mSDLsf, nullptr, tempSurface2->pixels, tempSurface2->pitch);
		SDL_FreeSurface(tempSurface2);

		(*handledBlob)[frame].mColor = mBlobColor[player];
	}
}


void RenderManagerSDL::showShadow(bool shadow)
{
	mShowShadow = shadow;
}

void RenderManagerSDL::drawText(const std::string& text, Vector2 position, unsigned int flags)
{
	drawTextImpl(text, position, flags);
}

void RenderManagerSDL::drawTextImpl(const std::string& text, Vector2 position, unsigned int flags)
{
	int FontSize = (flags & TF_SMALL_FONT ? FONT_WIDTH_SMALL : FONT_WIDTH_NORMAL);
	int length = 0;

	for (auto iter = text.cbegin(); iter != text.cend(); )
	{
		int index = getNextFontIndex(iter);

		if (flags & TF_OBFUSCATE)
			index = FONT_INDEX_ASTERISK;

		SDL_Rect charRect;
		charRect.x = lround(position.x) + length;
		charRect.y = lround(position.y);

		if (flags & TF_SMALL_FONT)
		{
			charRect.w = FONT_WIDTH_SMALL;
			charRect.h = FONT_WIDTH_SMALL;
			if (flags & TF_HIGHLIGHT)
			{
				SDL_RenderCopy(mRenderer, mHighlightFont[index], nullptr, &charRect);
			}
			else
			{
				SDL_RenderCopy(mRenderer,mFont[index], nullptr, &charRect);
			}
		}
		else
		{
			if (flags & TF_HIGHLIGHT)
			{
				SDL_QueryTexture(mHighlightFont[index], nullptr, nullptr, &charRect.w, &charRect.h);
				SDL_RenderCopy(mRenderer, mHighlightFont[index], nullptr, &charRect);
			}
			else
			{
				SDL_QueryTexture(mHighlightFont[index], nullptr, nullptr, &charRect.w, &charRect.h);
				SDL_RenderCopy(mRenderer,mFont[index], nullptr, &charRect);
			}
		}

		length += FontSize;
	}
}

void RenderManagerSDL::drawImage(const std::string& filename, Vector2 position, Vector2 size)
{
	BufferedImage* imageBuffer = mImageMap[filename];

	if (!imageBuffer)
	{
		imageBuffer = new BufferedImage;
		SDL_Surface* tmpSurface = loadSurface(filename);
		SDL_SetColorKey(tmpSurface, SDL_TRUE,
				SDL_MapRGB(tmpSurface->format, 0, 0, 0));
		imageBuffer->sdlImage = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
		imageBuffer->w = tmpSurface->w;
		imageBuffer->h = tmpSurface->h;
		SDL_FreeSurface(tmpSurface);
		mImageMap[filename] = imageBuffer;
	}

	if (size == Vector2(0,0))
	{
		// No scaling
		const SDL_Rect blitRect = {
			(short)lround(position.x - float(imageBuffer->w) / 2.0),
			(short)lround(position.y - float(imageBuffer->h) / 2.0),
			(short)imageBuffer->w,
			(short)imageBuffer->h
		};
		SDL_RenderCopy(mRenderer, imageBuffer->sdlImage, nullptr, &blitRect);
	}
	else
	{
		// Scaling
		const SDL_Rect blitRect = {
			(short)lround(position.x - float(size.x) / 2.0),
			(short)lround(position.y - float(size.y) / 2.0),
			(short)size.x,
			(short)size.y
		};
		SDL_RenderCopy(mRenderer, imageBuffer->sdlImage, nullptr, &blitRect);
	}

}

void RenderManagerSDL::drawOverlay(float opacity, Vector2 pos1, Vector2 pos2, Color col)
{
	SDL_Rect ovRect;
	ovRect.x = (int)lround(pos1.x);
	ovRect.y = (int)lround(pos1.y);
	ovRect.w = (int)lround(pos2.x - pos1.x);
	ovRect.h = (int)lround(pos2.y - pos1.y);
	SDL_SetTextureAlphaMod(mOverlayTexture, lround(opacity * 255));
	SDL_SetTextureColorMod(mOverlayTexture, col.r, col.g, col.b);
	SDL_RenderCopy(mRenderer, mOverlayTexture, nullptr, &ovRect);
}

void RenderManagerSDL::drawBlob(const Vector2& pos, const Color& col)
{
	SDL_Rect position;
	position.x = (int)lround(pos.x);
	position.y = (int)lround(pos.y);

	static int toDraw = 0;

	setBlobColor(toDraw, col);
	/// \todo this recolores the current frame (0)
	/// + shadows; that's not exactly what we want
	colorizeBlobs(toDraw, 0);


	//  Second dirty workaround in the function to have the right position of blobs in the GUI
	position.x = position.x - (int)(75/2);
	position.y = position.y - (int)(89/2);

	if(toDraw == 1)
	{
		SDL_QueryTexture(mRightBlob[0].mSDLsf, nullptr, nullptr, &position.w, &position.h);
		SDL_RenderCopy(mRenderer, mRightBlob[0].mSDLsf, nullptr, &position);
		toDraw = 0;
	}
	else
	{
		SDL_QueryTexture(mLeftBlob[0].mSDLsf, nullptr, nullptr, &position.w, &position.h);
		SDL_RenderCopy(mRenderer, mLeftBlob[0].mSDLsf, nullptr, &position);
		toDraw = 1;
	}
}

void RenderManagerSDL::drawParticle(const Vector2& pos, int player)
{
	SDL_Rect blitRect = {
		(short)lround(pos.x - float(9) / 2.0),
		(short)lround(pos.y - float(9) / 2.0),
		(short)9,
		(short)9,
	};

	DynamicColoredTexture blood = player == LEFT_PLAYER ? mLeftBlobBlood : mRightBlobBlood;

	SDL_RenderCopy(mRenderer, blood.mSDLsf, nullptr, &blitRect);
}

void RenderManagerSDL::refresh()
{
	SDL_SetRenderTarget(mRenderer, nullptr);

	// We have a resizeable window
	// Resize renderer if needed
	// TODO: We should catch the resize event
	SDL_Rect renderRect;
	int windowX;
	int windowY;
	SDL_RenderGetViewport(mRenderer, &renderRect);
	SDL_GetWindowSize(mWindow, &windowX, &windowY);
	if (renderRect.w != windowX || renderRect.h != windowY)
	{
		renderRect.w = windowX;
		renderRect.h = windowY;
		SDL_RenderSetViewport(mRenderer, &renderRect);
	}

	SDL_RenderCopy(mRenderer, mRenderTarget, nullptr, nullptr);
	SDL_RenderPresent(mRenderer);
	SDL_SetRenderTarget(mRenderer, mRenderTarget);
}

void RenderManagerSDL::drawGame(const DuelMatchState& gameState)
{
	// a long court, or the dash (its trail): the court drawing of the team games
	if (MatchSettings::courtWidth() != MatchSettings::DEFAULT_WIDTH || MatchSettings::anyDash() || MatchSettings::anyPower())
	{
		CourtView v;
		v.width = MatchSettings::courtWidth();
		v.ball = gameState.getBallPosition();
		v.ballRot = gameState.getBallRotation();
		v.blobs = 2;
		for (int i = 0; i < 2; ++i)
		{
			v.blobPos[i] = gameState.getBlobPosition((PlayerSide)i);
			v.blobAnim[i] = gameState.getBlobState((PlayerSide)i);
			v.blobColor[i] = mBlobColor[i];
			v.blobPower[i] = (uint8_t)MatchSettings::power(i);
			v.blobPowerState[i] = gameState.getBlobPower((PlayerSide)i);
			v.blobVel[i] = gameState.getBlobVelocity((PlayerSide)i);
			// dash trail: positions while dashing, fading out afterwards
			auto& t = mDashTrail[i];
			if (gameState.getBlobDash((PlayerSide)i) != 0)
			{
				t.push_back(v.blobPos[i]);
				if (t.size() > 12) t.erase(t.begin());
			}
			else if (!t.empty())
				t.erase(t.begin(), t.begin() + std::min<size_t>(2, t.size()));
			for (size_t k = 0; k < t.size(); k += 2)
				v.ghosts.push_back({t[k], i, v.blobAnim[i], 0.08f + 0.42f * (k + 1) / t.size()});
		}
		drawCourt(v);
		return;
	}
	SDL_RenderCopy(mRenderer, mBackground, nullptr, nullptr);

	SDL_Rect position;

	// Ball marker
	position.y = 5;
	position.x = (int)lround(gameState.getBallPosition().x - 2.5);
	position.w = 5;
	position.h = 5;
	SDL_RenderCopy(mRenderer, mMarker[(int)SDL_GetTicks() % 1000 >= 500], nullptr, &position);

	// Mouse marker
	position.y = 590;
	position.x = (int)lround(mMouseMarkerPosition - 2.5);
	position.w = 5;
	position.h = 5;
	SDL_RenderCopy(mRenderer, mMarker[(int)SDL_GetTicks() % 1000 >= 500], nullptr, &position);

	if(mShowShadow)
	{
		// Ball Shadow
		position = ballShadowRect(ballShadowPosition(gameState.getBallPosition()));
		SDL_RenderCopy(mRenderer, mBallShadow, nullptr, &position);

		// Left blob shadow
		position = blobShadowRect(blobShadowPosition(gameState.getBlobPosition(LEFT_PLAYER)));
		int animationState = int(gameState.getBlobState(LEFT_PLAYER)) % 5;
		SDL_RenderCopy(mRenderer, mLeftBlobShadow[animationState].mSDLsf, nullptr, &position);

		// Right blob shadow
		position = blobShadowRect(blobShadowPosition(gameState.getBlobPosition(RIGHT_PLAYER)));
		animationState = int(gameState.getBlobState(RIGHT_PLAYER)) % 5;
		SDL_RenderCopy(mRenderer, mRightBlobShadow[animationState].mSDLsf, nullptr, &position);
	}

	// Restore the rod
	position.x = 400 - 7;
	position.y = 300;
	SDL_Rect rodPosition;
	rodPosition.x = 400 - 7;
	rodPosition.y = 300;
	rodPosition.w = 14;
	rodPosition.h = 300;
	SDL_RenderCopy(mRenderer, mBackground, &rodPosition, &rodPosition);

#if !BLOBBY_FEATURE_HAS_BACKBUTTON
	position.x = 400 - 35;
	position.y = 70;
	position.w = 70;
	position.h = 82;
	SDL_RenderCopy(mRenderer, mBackFlag, 0, &position);
#endif

	// Drawing the Ball
	position = ballRect(gameState.getBallPosition());
	int animationState = int(gameState.getBallRotation() / M_PI / 2 * 16) % 16;
	SDL_RenderCopy(mRenderer, mBall[animationState], nullptr, &position);

	// update blob colors
	int leftFrame = int(gameState.getBlobState(LEFT_PLAYER)) % 5;
	int rightFrame = int(gameState.getBlobState(RIGHT_PLAYER)) % 5;
	colorizeBlobs(LEFT_PLAYER, leftFrame);
	colorizeBlobs(RIGHT_PLAYER, rightFrame);

	// Drawing left blob
	position = blobRect(gameState.getBlobPosition(LEFT_PLAYER));
	SDL_RenderCopy( mRenderer, mLeftBlob[leftFrame].mSDLsf, nullptr, &position);

	// Drawing right blob
	position = blobRect(gameState.getBlobPosition(RIGHT_PLAYER));
	SDL_RenderCopy(mRenderer, mRightBlob[rightFrame].mSDLsf, nullptr, &position);
}

SDL_Texture* RenderManagerSDL::blobTexture(int set, int frame, const Color& color, bool shadow)
{
	ColoredSet& cs = mCourtBlob[set];
	SDL_Texture*& tex = shadow ? cs.shadow[frame] : cs.tex[frame];
	Color& have = shadow ? cs.shadowCol[frame] : cs.col[frame];
	if (!tex || have != color)
	{
		if (tex)
			SDL_DestroyTexture(tex);
		SDL_Surface* s = colorSurface(shadow ? mStandardBlobShadow[frame] : mStandardBlob[frame], color);
		tex = SDL_CreateTextureFromSurface(mRenderer, s);
		SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
		SDL_FreeSurface(s);
		have = color;
	}
	return tex;
}

void RenderManagerSDL::drawCourtLines(int W, int oy)
{
	// the stadium's court lines, measured on the 800 px picture, stretched to the court in use
	auto sx = [&](float x) { return (int)lround(W / 2.f + (x - 400) * W / 800.f); };
	SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(mRenderer, 190, 180, 222, 200);
	SDL_Rect back = {sx(70), oy + 414, sx(732) - sx(70), 4};
	SDL_Rect front = {sx(0), oy + 585, sx(800) - sx(0), 4};
	SDL_RenderFillRect(mRenderer, &back);
	SDL_RenderFillRect(mRenderer, &front);
	for (int y = 418; y < 585; ++y)
	{
		float t = (y - 416) / 170.f;
		SDL_Rect l = {sx(70 - 70 * t) - 2, oy + y, 5, 1};
		SDL_Rect r = {sx(731 + 68 * t) - 2, oy + y, 5, 1};
		SDL_RenderFillRect(mRenderer, &l);
		SDL_RenderFillRect(mRenderer, &r);
	}
	SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_NONE);
}

SDL_Texture* RenderManagerSDL::wideBackground()
{
	if (!mWideTried)
	{
		mWideTried = true;
		std::string name = mBackgroundName;
		std::size_t dot = name.rfind(".bmp");
		if (dot != std::string::npos)
		{
			name = name.substr(0, dot) + "-wide.bmp";
			try
			{
				SDL_Surface* s = loadSurface(name);
				if (s->w == 1400 && s->h == 1050)
					mWideBackground = SDL_CreateTextureFromSurface(mRenderer, s);
				SDL_FreeSurface(s);
			}
			catch (...)
			{
				mWideBackground = nullptr;
			}
		}
	}
	return mWideBackground;
}

void RenderManagerSDL::drawCourt(const CourtView& v, const SDL_Rect* dest)
{
	// the world is drawn 1:1 into a texture as wide as the court (and 3/4 as high),
	// with the ground 100 px above its bottom like on the normal screen,
	// then scaled into dest. Extra sky/sand comes from mirrored copies of the background.
	const int W = (int)lround(v.width);
	const int H = (int)lround(v.width * 0.75f);
	const int oy = H - 600;           // world y -> texture y
	const int bx = W / 2 - 400;       // where the 800 px background sits

	if (!mWorld || mWorldW != W || mWorldH != H)
	{
		if (mWorld)
			SDL_DestroyTexture(mWorld);
		mWorld = SDL_CreateTexture(mRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W, H);
		mWorldW = W; mWorldH = H;
	}
	SDL_Texture* screenTarget = SDL_GetRenderTarget(mRenderer);
	SDL_SetRenderTarget(mRenderer, mWorld);

	// background: sky strip on top, the picture in the middle, mirrored copies at the sides
	// the standard court shows the original picture itself, exactly as the classic game does
	SDL_Texture* wide = W > 800 && v.stage <= 0 ? wideBackground() : nullptr;
	if (v.stage > 0)
	{
		// a stage: the menu's look exactly (the picture, the dark veil), the blobs standing on nothing but
		// their own soft shadows
		SDL_Rect all = {0, 0, W, H};
		SDL_RenderCopy(mRenderer, mBackground, nullptr, &all);
		SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
		SDL_SetRenderDrawColor(mRenderer, 0, 0, 0, (Uint8)(std::min(1.f, v.stage) * 255));
		SDL_RenderFillRect(mRenderer, &all);
		SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_NONE);
		if (SDL_Texture* g = glow())
		{
			// a soft stage light: a wide glow from above onto the middle, where the blobs stand
			SDL_SetTextureBlendMode(g, SDL_BLENDMODE_ADD);
			SDL_SetTextureColorMod(g, 70, 80, 110);
			SDL_SetTextureAlphaMod(g, 255);
			SDL_FRect beam = {W / 2.f - 520, 40, 1040, 640};
			SDL_RenderCopyF(mRenderer, g, nullptr, &beam);
			SDL_SetTextureColorMod(g, 90, 90, 100);
			SDL_FRect floorLight = {W / 2.f - 420, 300, 840, 220};
			SDL_RenderCopyF(mRenderer, g, nullptr, &floorLight);
			SDL_SetTextureBlendMode(g, SDL_BLENDMODE_BLEND);
			for (int i = 0; i < v.blobs; ++i)
			{
				const float k = v.blobScale[i] * team::powerSize(v.blobPower[i]);
				const float fx = v.blobPos[i].x, fy = v.blobPos[i].y + oy + 45;
				// a light pool in the blob's colour, then the dark contact shadow
				SDL_SetTextureColorMod(g, v.blobColor[i].r, v.blobColor[i].g, v.blobColor[i].b);
				SDL_SetTextureAlphaMod(g, 110);
				SDL_FRect pool = {fx - 120 * k, fy - 30 * k, 240 * k, 60 * k};
				SDL_RenderCopyF(mRenderer, g, nullptr, &pool);
				SDL_SetTextureColorMod(g, 0, 0, 0);
				SDL_SetTextureAlphaMod(g, 255);
				SDL_FRect shade = {fx - 58 * k, fy - 12 * k, 116 * k, 24 * k};
				SDL_RenderCopyF(mRenderer, g, nullptr, &shade);
				SDL_RenderCopyF(mRenderer, g, nullptr, &shade);
			}
			SDL_SetTextureColorMod(g, 255, 255, 255);
			SDL_SetTextureAlphaMod(g, 255);
		}
	}
	else if (wide)
	{
		// the wide picture has the original at its bottom middle: cut out the part for this court
		SDL_Rect src = {700 - W / 2, 1050 - H, W, H};
		SDL_RenderCopy(mRenderer, wide, &src, nullptr);
		if (mBackgroundName.find("strand1") != std::string::npos)
			drawCourtLines(W, oy);
	}
	else
	{
	// extra sky above the picture: flat, in the color of the open sky at the top middle
	if (oy > 0)
	{
		SDL_Rect src = {370, 1, 1, 1};
		SDL_Rect dst = {0, 0, W, oy};
		SDL_RenderCopy(mRenderer, mBackground, &src, &dst);
	}
	// a picture without a wide version: its outer columns stretched to the sides (never mirrored)
	SDL_Rect bg = {bx, oy, 800, 600};
	SDL_RenderCopy(mRenderer, mBackground, nullptr, &bg);
	if (bx > 0)
	{
		SDL_Rect srcL = {0, 0, 2, 600}, dstL = {0, oy, bx, 600};
		SDL_Rect srcR = {798, 0, 2, 600}, dstR = {bx + 800, oy, W - bx - 800, 600};
		SDL_RenderCopy(mRenderer, mBackground, &srcL, &dstL);
		SDL_RenderCopy(mRenderer, mBackground, &srcR, &dstR);
	}

	}

	auto at = [&](Vector2 p) { return Vector2(p.x, p.y + oy); };

	if (mShowShadow && v.stage <= 0)
	{
		SDL_Rect r = ballShadowRect(ballShadowPosition(v.ball));
		r.y += oy;
		SDL_RenderCopy(mRenderer, mBallShadow, nullptr, &r);
		for (int i = 0; i < v.blobs; ++i)
		{
			SDL_Rect b = blobShadowRect(blobShadowPosition(v.blobPos[i]));
			const float k = team::powerSize(v.blobPower[i]);
			if (k != 1.f)
			{
				const int cx = b.x + b.w / 2;
				b.w = int(b.w * k); b.h = int(b.h * k);
				b.x = cx - b.w / 2;
			}
			b.y += oy;
			SDL_RenderCopy(mRenderer, blobTexture(i, int(v.blobAnim[i]) % 5, v.blobColor[i], true), nullptr, &b);
		}
	}

	// the net pole above the shadows
	SDL_Rect rod = {400 - 7, 300, 14, 300};
	SDL_Rect rodDst = {bx + 400 - 7, oy + 300, 14, 300};
	if (v.stage <= 0)
		SDL_RenderCopy(mRenderer, mBackground, &rod, &rodDst);

	// dash trail: fading copies of the blob, oldest first
	for (const auto& g : v.ghosts)
	{
		if (g.blob < 0 || g.blob >= v.blobs) continue;
		SDL_Texture* t = blobTexture(g.blob, int(g.anim) % 5, v.blobColor[g.blob], false);
		const float k = team::powerSize(v.blobPower[g.blob]) * v.blobScale[g.blob];
		SDL_Rect b = powerBlobRect(at(g.pos), k, k);
		SDL_SetTextureAlphaMod(t, (Uint8)std::max(0.f, std::min(255.f, g.alpha * 255.f)));
		SDL_RenderCopy(mRenderer, t, nullptr, &b);
		SDL_SetTextureAlphaMod(t, 255);
	}

	// --- blob powers (team/Power.h): everything below is only drawn, the game never sees it
	FxChannel& fx = mFx[v.fxChannel];
	fx.tick++;
	{
		Vector2 bv = v.ball - fx.prevBall;
		if (std::abs(bv.x) > 60 || std::abs(bv.y) > 60) bv = Vector2(0, 0);
		fx.ballVel = bv;
		fx.prevBall = v.ball;
	}
	spawnPowerFx(fx, v);
	auto rnd = [](float lo, float hi) { return lo + (hi - lo) * (std::rand() % 1000) / 1000.f; };
	auto lerpCol = [](const Color& a, const Color& b, float t) {
		return Color(Uint8(a.r + (b.r - a.r) * t), Uint8(a.g + (b.g - a.g) * t), Uint8(a.b + (b.b - a.b) * t));
	};

	// ground cracks where a koloss landed
	for (size_t n = 0; n < fx.cracks.size();)
	{
		Crack& c = fx.cracks[n];
		if (++c.age >= c.maxAge) { fx.cracks.erase(fx.cracks.begin() + n); continue; }
		const float a = std::min(1.f, (c.maxAge - c.age) / 40.f);
		if (n % 6 == 0)
			drawShock(at(c.p[0]), 45, 45, true, Color(60, 35, 10), 0.45f * a, false);   // the dent under the feet
		for (int k = 0; k < 5; ++k)
		{
			drawThickLine(at(c.p[k]), at(c.p[k + 1]), 5.f - k * 0.7f, Color(55, 32, 10), 0.85f * a, false);
			drawThickLine(at(c.p[k]) + Vector2(0, 2), at(c.p[k + 1]) + Vector2(0, 2), 2.f, Color(255, 235, 190), 0.35f * a, false);
		}
		++n;
	}

	// the smash trail: a ribbon of fire behind the ball, embers flying off it
	if (fx.trailFrames > 0)
	{
		fx.trailFrames--;
		fx.ballTrail.push_back(v.ball);
		if (fx.ballTrail.size() > 16) fx.ballTrail.erase(fx.ballTrail.begin());
		const float fade = std::min(1.f, fx.trailFrames / 25.f);
		drawRibbon(fx.ballTrail, oy, 50, Color(200, 40, 0), 0.7f * fade, false);
		drawRibbon(fx.ballTrail, oy, 34, Color(255, 140, 20), 0.9f * fade, true);
		drawRibbon(fx.ballTrail, oy, 14, Color(255, 250, 210), fade, true);
		for (int e = 0; e < 3 && fade > 0.3f; ++e)
		{
			Particle q;
			q.kind = P_STREAK;
			q.pos = v.ball + Vector2(rnd(-12, 12), rnd(-12, 12));
			q.vel = fx.ballVel * -0.25f + Vector2(rnd(-2.5f, 2.5f), rnd(-3.f, 1.f));
			q.maxLife = rnd(12, 24); q.size = rnd(5, 9); q.gravity = -0.08f;
			q.col = Color(255, 240, 150); q.col2 = Color(255, 60, 0); q.additive = true;
			fx.parts.push_back(q);
		}
	}
	else
		fx.ballTrail.clear();

	// afterimages (the air jump of a springer): glowing copies left behind
	for (size_t n = 0; n < fx.after.size();)
	{
		Afterimage& g = fx.after[n];
		if (++g.age >= g.maxAge || g.blob >= v.blobs) { fx.after.erase(fx.after.begin() + n); continue; }
		SDL_Texture* t = blobTexture(g.blob, int(g.anim) % 5, v.blobColor[g.blob], false);
		drawBlobCopy(t, powerBlobRect(at(g.pos), g.sx, g.sy), g.col, 0.55f * (1 - g.age / g.maxAge));
		++n;
	}

	// a heavy ball (KOLOSS hit): a dark aura, a dark trail, smoke behind it
	bool heavyBall = false;
	for (int i = 0; i < v.blobs && i < 4; ++i)
		heavyBall = heavyBall || v.blobPowerState[i].heavy;
	if (heavyBall)
	{
		fx.heavyTrail.push_back(v.ball);
		if (fx.heavyTrail.size() > 12) fx.heavyTrail.erase(fx.heavyTrail.begin());
		drawRibbon(fx.heavyTrail, oy, 70, Color(35, 20, 30), 0.85f, false);
		drawRibbon(fx.heavyTrail, oy, 26, Color(255, 110, 30), 0.7f, true);
		drawGlow(at(v.ball), 170, Color(25, 10, 20), 0.8f, false);
		drawGlow(at(v.ball), 100, Color(255, 90, 20), 0.35f, true);
		if (fx.tick % 2 == 0)
		{
			Particle q; q.kind = P_SMOKE;
			q.pos = v.ball + Vector2(rnd(-10, 10), rnd(-10, 10));
			q.vel = fx.ballVel * -0.15f + Vector2(rnd(-0.5f, 0.5f), rnd(-1.f, -0.2f));
			q.maxLife = rnd(18, 28); q.size = rnd(26, 38); q.grow = 0.9f;
			q.col = Color(70, 50, 60); q.col2 = Color(160, 150, 150);
			fx.parts.push_back(q);
		}
	}
	else
		fx.heavyTrail.clear();

	SDL_Rect ball = ballRect(at(v.ball));
	SDL_Texture* ballTex = mBall[int(v.ballRot / M_PI / 2 * 16) % 16];
	if (fx.trailFrames > 0)
	{
		const float fade = std::min(1.f, fx.trailFrames / 25.f);
		drawGlow(at(v.ball), 150, Color(255, 120, 0), 0.6f * fade, false);
		drawGlow(at(v.ball), 110, Color(255, 220, 120), 0.9f * fade, true);
	}
	if (heavyBall)
		SDL_SetTextureColorMod(ballTex, 150, 115, 100);   // heavy: a ball like stone
	SDL_RenderCopy(mRenderer, ballTex, nullptr, &ball);
	SDL_SetTextureColorMod(ballTex, 255, 255, 255);
	if (fx.trailFrames > 0)
		drawBlobCopy(ballTex, ball, Color(255, 150, 40), 0.7f * std::min(1.f, fx.trailFrames / 25.f));

	for (int i = 0; i < v.blobs; ++i)
	{
		const int p = v.blobPower[i];
		const team::PowerState& ps = v.blobPowerState[i];
		const Vector2 pos = at(v.blobPos[i]);
		const float k = team::powerSize(p) * v.blobScale[i];
		const Vector2 mid(pos.x, pos.y + 45 - 44.5f * k);   // middle of the drawn blob
		const bool inAir = v.blobPos[i].y < GROUND_PLANE_HEIGHT - 4;
		float sx = k, sy = k;
		if (p == team::POWER_SPRINGER)
		{
			// a springy shape: a little stretched, more while rising fast, squashed by an air jump
			sx = 0.95f; sy = 1.06f;
			if (v.blobVel[i].y < -7) { sx = 0.88f; sy = 1.16f; }
			if (ps.fx == team::FX_AIRJUMP && ps.fxAge < 5) { sx = 1.18f; sy = 0.86f; }
		}
		if (p == team::POWER_KOLOSS && (ps.fx == team::FX_LAND || ps.fx == team::FX_STOMP) && ps.fxAge < 6)
		{
			// the koloss lands: squashed flat for a moment, more by a stomp
			const float s = (6 - ps.fxAge) / 6.f * (ps.fx == team::FX_STOMP ? 1.f : 0.5f);
			sx = k * (1 + 0.2f * s); sy = k * (1 - 0.18f * s);
		}
		if (p == team::POWER_KOLOSS && ps.stomping)
		{
			// diving down: stretched, speed lines above it
			sx = k * 0.88f; sy = k * 1.14f;
			for (int n = 0; n < 7; ++n)
			{
				const float ox = (n - 3.f) * 13 * k;
				const float len = 120 + 50 * std::sin(fx.tick * 0.9f + n * 1.7f);
				const float top = pos.y - 20 * k - std::abs(n - 3.f) * 10;
				drawStreak(Vector2(pos.x + ox, top), Vector2(0, 1), len, 9, Color(255, 245, 220), 0.85f, true);
			}
			drawGlow(Vector2(pos.x, pos.y - 10), 150 * k, Color(255, 200, 140), 0.35f, true);
			drawGlow(Vector2(pos.x, pos.y + 40), 140, Color(60, 30, 10), 0.35f, false);
		}
		SDL_Texture* tex = blobTexture(i, int(v.blobAnim[i]) % 5, v.blobColor[i], false);
		const float squash = v.blobSquash[i];
		if (squash != 1.f)
		{
			sx /= std::sqrt(squash);
			sy *= squash;
		}
		const SDL_Rect b = powerBlobRect(pos, sx, sy);
		const int glowLevel = team::powerGlow(ps, p);
		const float pulse = 0.5f + 0.5f * std::sin(fx.tick * 0.2f + i);

		// under the blob
		if (p == team::POWER_KOLOSS)
			drawGlow(Vector2(pos.x, pos.y + 40), 170, Color(0, 0, 0), 0.3f, false);
		if (p == team::POWER_SPRINGER && ps.airJump && inAir)
		{
			// the air jump is ready: a jet of light under the feet
			drawGlow(Vector2(pos.x, pos.y + 50), 90 + 14 * pulse, Color(0, 150, 255), 0.55f, false);
			drawGlow(Vector2(pos.x, pos.y + 48), 55, Color(160, 240, 255), 0.8f, true);
			drawStreak(Vector2(pos.x, pos.y + 44), Vector2(0, 1), 34 + 10 * pulse, 16, Color(120, 230, 255), 0.7f, true);
			if (fx.tick % 2 == 0)
			{
				Particle q; q.kind = P_STREAK;
				q.pos = Vector2(v.blobPos[i].x + rnd(-14, 14), v.blobPos[i].y + 46);
				q.vel = Vector2(rnd(-0.8f, 0.8f), rnd(2.5f, 5.f));
				q.maxLife = rnd(8, 14); q.size = rnd(4, 7);
				q.col = Color(220, 250, 255); q.col2 = Color(0, 120, 255); q.additive = true;
				fx.parts.push_back(q);
			}
		}
		if (glowLevel == 1)
		{
			// charged: a soft golden aura, an outline of light
			drawGlow(mid, 160 * k + 20 * pulse, Color(255, 140, 0), 0.4f + 0.2f * pulse, false);
			SDL_Rect o = b; const int g = 5;
			o.x -= g; o.y -= g; o.w += 2 * g; o.h += 2 * g;
			drawBlobCopy(tex, o, Color(255, 190, 40), 0.55f + 0.3f * pulse);
		}
		else if (glowLevel == 2)
		{
			// armed: blazing, a thick outline of fire, light on the ground
			drawGlow(Vector2(pos.x, pos.y + 44), 200, Color(255, 160, 0), 0.6f, true);
			drawGlow(mid, 260 * k + 40 * pulse, Color(255, 100, 0), 0.75f, false);
			drawGlow(mid, 180 * k, Color(255, 220, 80), 0.9f, true);
			SDL_Rect o = b; const int g = 9 + int(4 * pulse);
			o.x -= g; o.y -= g; o.w += 2 * g; o.h += 2 * g;
			drawBlobCopy(tex, o, Color(255, 200, 60), 1.f);
			drawBlobCopy(tex, o, Color(255, 120, 0), 0.8f);
		}

		if (squash != 1.f)
		{
			// between pixels, filtered: a breath of a few pixels moves smoothly instead of in steps
			const float w = 75 * sx, h = 89 * sy;
			const SDL_FRect f = {pos.x - w / 2, pos.y + 45 - h, w, h};
			SDL_SetTextureScaleMode(tex, SDL_ScaleModeLinear);
			SDL_RenderCopyF(mRenderer, tex, nullptr, &f);
			SDL_SetTextureScaleMode(tex, SDL_ScaleModeNearest);
		}
		else
			SDL_RenderCopy(mRenderer, tex, nullptr, &b);
		if (fx.armFlash[i] > 0)
		{
			drawBlobCopy(tex, b, Color(255, 255, 255), fx.armFlash[i] / 5.f);
			fx.armFlash[i]--;
		}

		// over the blob
		if (glowLevel >= 1)
		{
			// electric sparks orbiting the blob, faster when armed
			const int count = glowLevel == 2 ? 4 : 3;
			const float speed = glowLevel == 2 ? 0.32f : 0.14f;
			const float rad = (glowLevel == 2 ? 58 : 50) * k;
			for (int n = 0; n < count; ++n)
			{
				const float a = fx.tick * speed + n * 6.2831853f / count + i;
				const Vector2 c(mid.x + std::cos(a) * rad, mid.y + std::sin(a) * rad * 0.8f);
				const Vector2 tang(-std::sin(a), std::cos(a) * 0.8f);
				drawStreak(c, tang, 26, 7, Color(255, 230, 120), 0.9f, true);
				drawGlow(c, 22, Color(255, 255, 220), 1.f, true);
			}
		}
		if (glowLevel == 2)
		{
			// lightning arcs from the blob outwards, with branches
			for (int n = 0; n < 3; ++n)
			{
				const float a = rnd(0, 6.283f);
				const float r0 = 30 * k, r1 = rnd(75, 110) * k;
				drawBolt(Vector2(mid.x + std::cos(a) * r0, mid.y + std::sin(a) * r0),
					Vector2(mid.x + std::cos(a) * r1, mid.y + std::sin(a) * r1), Color(255, 250, 190), 2);
			}
			if (fx.tick % 2 == 0)
			{
				Particle q; q.kind = P_STREAK;
				q.pos = v.blobPos[i] + Vector2(rnd(-30, 30), rnd(-20, 30));
				q.vel = Vector2(rnd(-1, 1), rnd(-5, -2));
				q.maxLife = rnd(10, 18); q.size = rnd(4, 7);
				q.col = Color(255, 250, 200); q.col2 = Color(255, 80, 0); q.additive = true;
				fx.parts.push_back(q);
			}
		}
		else if (glowLevel == 1 && fx.tick % 17 == (unsigned)(i * 5) % 17)
		{
			const float a = rnd(0, 6.283f);
			drawBolt(Vector2(mid.x + std::cos(a) * 34, mid.y + std::sin(a) * 34),
				Vector2(mid.x + std::cos(a) * 70, mid.y + std::sin(a) * 70), Color(255, 235, 140), 1);
		}
		if (p == team::POWER_KOLOSS && !inAir && std::abs(v.blobVel[i].x) > 2 && fx.tick % 9 == (unsigned)i)
		{
			// heavy steps raise a little dust
			Particle q; q.kind = P_SMOKE;
			q.pos = Vector2(v.blobPos[i].x - (v.blobVel[i].x > 0 ? 25 : -25), v.blobPos[i].y + 42);
			q.vel = Vector2(-v.blobVel[i].x * 0.2f, rnd(-1.2f, -0.4f));
			q.maxLife = rnd(18, 26); q.size = rnd(18, 26); q.grow = 0.7f;
			q.col = Color(235, 215, 170); q.col2 = Color(235, 215, 170);
			fx.parts.push_back(q);
		}
	}

	// particles
	for (size_t n = 0; n < fx.parts.size();)
	{
		Particle& q = fx.parts[n];
		q.life += 1;
		if (q.life >= q.maxLife) { fx.parts.erase(fx.parts.begin() + n); continue; }
		q.pos = q.pos + q.vel;
		q.vel.y += q.gravity;
		q.vel = q.vel * q.drag;
		q.size += q.grow;
		if (q.kind == P_CHUNK && q.pos.y > q.floor)
		{
			q.pos.y = q.floor;
			q.vel.y = -q.vel.y * 0.4f;
			q.vel.x *= 0.6f;
		}
		const float t = q.life / q.maxLife;
		const Color c = lerpCol(q.col, q.col2, t);
		switch (q.kind)
		{
			case P_STREAK:
			{
				const float sp = q.vel.length();
				const Vector2 dir = sp > 0.01f ? q.vel / sp : Vector2(0, 1);
				drawStreak(at(q.pos), dir, q.size * 1.5f + sp * 3.f, q.size * (1 - t * 0.5f), c, 1 - t * t, q.additive);
				break;
			}
			case P_CHUNK:
			{
				const float a = std::min(1.f, (1 - t) * 3);
				SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
				SDL_SetRenderDrawColor(mRenderer, c.r, c.g, c.b, Uint8(a * 255));
				const Vector2 w = at(q.pos);
				SDL_Rect r = {int(w.x - q.size / 2), int(w.y - q.size / 2), int(q.size), int(q.size)};
				SDL_RenderFillRect(mRenderer, &r);
				break;
			}
			case P_SMOKE:
				drawGlow(at(q.pos), q.size, c, (1 - t) * 0.75f, false);
				break;
			default:
				drawGlow(at(q.pos), q.size, c, q.additive ? 1 - t : (1 - t) * 0.8f, q.additive);
		}
		++n;
	}
	// shock waves
	for (size_t n = 0; n < fx.rings.size();)
	{
		Ring& r = fx.rings[n];
		if (++r.age >= r.maxAge) { fx.rings.erase(fx.rings.begin() + n); continue; }
		const float t = r.age / r.maxAge;
		const float ease = 1 - (1 - t) * (1 - t) * (1 - t);
		drawShock(at(r.pos), r.radius * (0.15f + 0.85f * ease), r.width * (1 - t * 0.6f), r.flat, r.col, 1 - t, r.additive);
		++n;
	}

	// the impact frame of a smash: the court goes dark for a moment, the smasher and the ball glow
	const bool impactNow = fx.impact > 0;
	if (fx.impact > 0)
	{
		SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
		SDL_SetRenderDrawColor(mRenderer, 20, 6, 30, fx.impact >= 3 ? 225 : 170);
		SDL_RenderFillRect(mRenderer, nullptr);
		const int i = fx.impactBlob;
		if (i >= 0 && i < v.blobs)
		{
			SDL_Texture* t = blobTexture(i, int(v.blobAnim[i]) % 5, v.blobColor[i], false);
			const float k = team::powerSize(v.blobPower[i]);
			const SDL_Rect r = powerBlobRect(at(v.blobPos[i]), k, k);
			SDL_RenderCopy(mRenderer, t, nullptr, &r);
			drawBlobCopy(t, r, Color(255, 200, 80), 1.f);
			drawBlobCopy(t, r, Color(255, 255, 255), 0.8f);
		}
		drawGlow(at(v.ball), 200, Color(255, 150, 30), 1.f, true);
		SDL_RenderCopy(mRenderer, ballTex, nullptr, &ball);
		drawBlobCopy(ballTex, ball, Color(255, 255, 255), 1.f);
		drawBlobCopy(ballTex, ball, Color(255, 255, 255), 1.f);
		fx.impact--;
	}
	// speed lines flying out of the smash
	for (size_t n = 0; n < fx.lines.size();)
	{
		SpeedLines& s = fx.lines[n];
		if (++s.age >= s.maxAge) { fx.lines.erase(fx.lines.begin() + n); continue; }
		const float t = s.age / s.maxAge;
		for (int m = 0; m < 28; ++m)
		{
			const Vector2 dir(std::cos(s.ang[m]), std::sin(s.ang[m]));
			const float r0 = 50 + t * 260, len = s.len[m] * (1 - t * 0.5f);
			drawStreak(at(s.pos) + dir * (r0 + len), dir, len, 5 * (1 - t), Color(255, 250, 220), 1 - t, true);
		}
		++n;
	}

	SDL_SetRenderTarget(mRenderer, screenTarget);
	SDL_Rect full = {0, 0, 800, 600};
	const SDL_Rect d0 = dest ? *dest : full;
	SDL_Rect d = d0;
	// shaking (trauma: smooth, strong for a smash, gentle for a landing), the push of a hit and a zoom punch;
	// the court is zoomed in as far as it moves, so its edges never show
	const float scale = d.w / 800.f;
	float ox = fx.kick.x * scale, oyy = fx.kick.y * scale;
	if (fx.trauma > 0)
	{
		const float s = fx.trauma * fx.trauma * 20 * scale;
		const float tt = fx.tick * 0.9f;
		ox += s * (std::sin(tt * 1.7f) * 0.6f + std::sin(tt * 3.1f + 1) * 0.4f);
		oyy += s * (std::sin(tt * 2.3f + 2) * 0.6f + std::sin(tt * 3.7f) * 0.4f);
		fx.trauma = std::max(0.f, fx.trauma - 0.035f);
	}
	fx.kick = fx.kick * 0.78f;
	const float grow = std::max(std::abs(ox), std::abs(oyy)) * 2 + fx.punch * d.w;
	fx.punch *= 0.8f;
	if (grow > 0.5f)
	{
		const int gx = int(grow), gy = int(grow * d.h / std::max(1, d.w));
		d.x -= gx; d.y -= gy; d.w += 2 * gx; d.h += 2 * gy;
	}
	d.x += int(ox); d.y += int(oyy);
	SDL_RenderSetClipRect(mRenderer, &d0);
	SDL_RenderCopy(mRenderer, mWorld, nullptr, &d);
	if (impactNow)
		;   // the white flash follows the dark impact frame
	else if (fx.flash > 0.01f)
	{
		SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_ADD);
		SDL_SetRenderDrawColor(mRenderer, 255, 240, 200, (Uint8)(fx.flash * 120));
		SDL_RenderFillRect(mRenderer, &d0);
		SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
		fx.flash *= 0.7f;
	}
	else
		fx.flash = 0;
	SDL_RenderSetClipRect(mRenderer, nullptr);

	const float sx = d.w / float(W), sy = d.h / float(H);
	if (v.ballMarker && v.ball.y + oy < 0)
	{
		SDL_Rect m = {int(d.x + v.ball.x * sx - 2.5f), d.y + 5, 5, 5};
		SDL_RenderCopy(mRenderer, mMarker[(int)SDL_GetTicks() % 1000 >= 500], nullptr, &m);
	}
	for (int i = 0; i < v.blobs; ++i)
	{
		if (v.label[i].empty())
			continue;
		float x = d.x + v.blobPos[i].x * sx - v.label[i].size() * FONT_WIDTH_SMALL / 2.f;
		float y = d.y + (v.blobPos[i].y + oy - 70) * sy;
		drawText(v.label[i], Vector2(x, y), TF_SMALL_FONT);
	}
}

// ---------------------------------------------------------------- blob power effects

SDL_Rect RenderManagerSDL::powerBlobRect(const Vector2& pos, float sx, float sy)
{
	// the feet stay where a normal blob's are (45 px under its position)
	const int w = (int)lround(75 * sx), h = (int)lround(89 * sy);
	return SDL_Rect{(int)lround(pos.x) - w / 2, (int)lround(pos.y + 45) - h, w, h};
}

SDL_Texture* RenderManagerSDL::glow()
{
	if (mGlow)
		return mGlow;
	const int N = 64;
	SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormat(0, N, N, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!sf)
		return nullptr;
	Uint32* px = (Uint32*)sf->pixels;
	for (int y = 0; y < N; ++y)
		for (int x = 0; x < N; ++x)
		{
			const float dx = (x + 0.5f - N / 2.f) / (N / 2.f), dy = (y + 0.5f - N / 2.f) / (N / 2.f);
			const float r = std::sqrt(dx * dx + dy * dy);
			const float a = r >= 1 ? 0 : (1 - r) * (1 - r * 0.5f);
			px[y * (sf->pitch / 4) + x] = SDL_MapRGBA(sf->format, 255, 255, 255, (Uint8)(a * 255));
		}
	mGlow = SDL_CreateTextureFromSurface(mRenderer, sf);
	SDL_FreeSurface(sf);
	return mGlow;
}

void RenderManagerSDL::drawGlow(const Vector2& at, float size, const Color& col, float alpha, bool additive)
{
	SDL_Texture* t = glow();
	if (!t || alpha <= 0)
		return;
	SDL_SetTextureBlendMode(t, additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
	SDL_SetTextureColorMod(t, col.r, col.g, col.b);
	SDL_SetTextureAlphaMod(t, (Uint8)(std::min(1.f, alpha) * 255));
	SDL_Rect r = {(int)lround(at.x - size / 2), (int)lround(at.y - size / 2), (int)lround(size), (int)lround(size)};
	SDL_RenderCopy(mRenderer, t, nullptr, &r);
}

void RenderManagerSDL::drawBlobCopy(SDL_Texture* t, const SDL_Rect& r, const Color& col, float alpha)
{
	// a copy of a sprite added on top in one color: an outline of light (drawn bigger, behind), a white flash
	if (!t || alpha <= 0)
		return;
	SDL_SetTextureBlendMode(t, SDL_BLENDMODE_ADD);
	SDL_SetTextureColorMod(t, col.r, col.g, col.b);
	SDL_SetTextureAlphaMod(t, (Uint8)(std::min(1.f, alpha) * 255));
	SDL_RenderCopy(mRenderer, t, nullptr, &r);
	SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	SDL_SetTextureColorMod(t, 255, 255, 255);
	SDL_SetTextureAlphaMod(t, 255);
}

namespace
{
	SDL_Vertex vtx(float x, float y, const Color& c, float a)
	{
		SDL_Vertex v;
		v.position.x = x; v.position.y = y;
		v.color.r = c.r; v.color.g = c.g; v.color.b = c.b;
		v.color.a = (Uint8)(std::max(0.f, std::min(1.f, a)) * 255);
		v.tex_coord.x = 0; v.tex_coord.y = 0;
		return v;
	}
}

void RenderManagerSDL::drawShock(const Vector2& at, float r, float w, bool flat, const Color& col, float alpha, bool additive)
{
	// a shock wave: a soft band, brightest at its outer edge
	if (alpha <= 0 || r <= 0)
		return;
	const int N = 48;
	const float ry = flat ? 0.28f : 1.f;
	const float rIn = std::max(0.f, r - w), rOut = r + w * 0.35f;
	std::vector<SDL_Vertex> v;
	std::vector<int> idx;
	v.reserve(N * 3);
	idx.reserve(N * 12);
	for (int n = 0; n < N; ++n)
	{
		const float a = n * 6.2831853f / N;
		const float c = std::cos(a), s = std::sin(a) * ry;
		v.push_back(vtx(at.x + c * rIn, at.y + s * rIn, col, 0));
		v.push_back(vtx(at.x + c * r, at.y + s * r, col, alpha));
		v.push_back(vtx(at.x + c * rOut, at.y + s * rOut, col, 0));
	}
	for (int n = 0; n < N; ++n)
	{
		const int a = n * 3, b = ((n + 1) % N) * 3;
		for (int k = 0; k < 2; ++k)
		{
			idx.push_back(a + k); idx.push_back(a + k + 1); idx.push_back(b + k);
			idx.push_back(b + k); idx.push_back(a + k + 1); idx.push_back(b + k + 1);
		}
	}
	SDL_SetRenderDrawBlendMode(mRenderer, additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
	SDL_RenderGeometry(mRenderer, nullptr, v.data(), (int)v.size(), idx.data(), (int)idx.size());
	SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
}

void RenderManagerSDL::drawStreak(const Vector2& head, const Vector2& dir, float len, float w, const Color& col, float alpha, bool additive)
{
	// a spark stretched along its way: bright at the head, thinning to nothing behind
	if (alpha <= 0)
		return;
	const Vector2 n(-dir.y, dir.x);
	const Vector2 tail = head - dir * len;
	const Vector2 side = head - dir * (w * 0.6f);
	SDL_Vertex v[4] = {
		vtx(head.x + dir.x * w * 0.5f, head.y + dir.y * w * 0.5f, col, alpha),
		vtx(side.x + n.x * w * 0.5f, side.y + n.y * w * 0.5f, col, alpha),
		vtx(side.x - n.x * w * 0.5f, side.y - n.y * w * 0.5f, col, alpha),
		vtx(tail.x, tail.y, col, 0)};
	const int idx[6] = {0, 1, 2, 1, 3, 2};
	SDL_SetRenderDrawBlendMode(mRenderer, additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
	SDL_RenderGeometry(mRenderer, nullptr, v, 4, idx, 6);
	SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
}

void RenderManagerSDL::drawThickLine(const Vector2& a, const Vector2& b, float w, const Color& col, float alpha, bool additive)
{
	const Vector2 d = b - a;
	const float len = std::max(0.01f, d.length());
	const Vector2 n(-d.y / len * w * 0.5f, d.x / len * w * 0.5f);
	SDL_Vertex v[4] = {vtx(a.x + n.x, a.y + n.y, col, alpha), vtx(a.x - n.x, a.y - n.y, col, alpha),
		vtx(b.x + n.x, b.y + n.y, col, alpha), vtx(b.x - n.x, b.y - n.y, col, alpha)};
	const int idx[6] = {0, 1, 2, 2, 1, 3};
	SDL_SetRenderDrawBlendMode(mRenderer, additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
	SDL_RenderGeometry(mRenderer, nullptr, v, 4, idx, 6);
	SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
}

void RenderManagerSDL::drawRibbon(const std::vector<Vector2>& pts, float oy, float headW, const Color& col, float alpha, bool additive)
{
	// a band along the points, from nothing at the oldest to headW at the newest
	const int n = (int)pts.size();
	if (n < 2 || alpha <= 0)
		return;
	std::vector<SDL_Vertex> v;
	std::vector<int> idx;
	for (int k = 0; k < n; ++k)
	{
		const Vector2 prev = pts[std::max(0, k - 1)], next = pts[std::min(n - 1, k + 1)];
		Vector2 d = next - prev;
		const float len = d.length();
		d = len > 0.01f ? d / len : Vector2(1, 0);
		const float t = k / float(n - 1);
		const float w = headW * 0.5f * std::pow(t, 0.7f);
		const Vector2 p(pts[k].x, pts[k].y + oy);
		v.push_back(vtx(p.x - d.y * w, p.y + d.x * w, col, alpha * t));
		v.push_back(vtx(p.x + d.y * w, p.y - d.x * w, col, alpha * t));
		if (k > 0)
		{
			const int a = (k - 1) * 2, b = k * 2;
			idx.push_back(a); idx.push_back(a + 1); idx.push_back(b);
			idx.push_back(b); idx.push_back(a + 1); idx.push_back(b + 1);
		}
	}
	SDL_SetRenderDrawBlendMode(mRenderer, additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
	SDL_RenderGeometry(mRenderer, nullptr, v.data(), (int)v.size(), idx.data(), (int)idx.size());
	SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
}

void RenderManagerSDL::drawBolt(const Vector2& from, const Vector2& to, const Color& col, int depth)
{
	// a jagged line of light with a glow around it, and a branch
	const int N = 7;
	Vector2 pts[N];
	const Vector2 d = to - from;
	const float len = std::max(1.f, d.length());
	const Vector2 n(-d.y / len, d.x / len);
	for (int k = 0; k < N; ++k)
	{
		const float t = k / float(N - 1);
		const float off = (k == 0 || k == N - 1) ? 0 : (std::rand() % 200 - 100) / 100.f * len * 0.13f;
		pts[k] = from + d * t + n * off;
	}
	for (int k = 0; k + 1 < N; ++k)
	{
		drawThickLine(pts[k], pts[k + 1], 7, Color(255, 150, 30), 0.45f, true);
		drawThickLine(pts[k], pts[k + 1], 2.5f, col, 1.f, true);
	}
	drawGlow(to, 26, Color(255, 230, 150), 0.8f, true);
	if (depth > 1)
	{
		const Vector2 s = pts[2 + std::rand() % 3];
		const float a = std::atan2(d.y, d.x) + ((std::rand() % 2) ? 0.7f : -0.7f);
		drawBolt(s, s + Vector2(std::cos(a), std::sin(a)) * (len * 0.45f), col, depth - 1);
	}
}

void RenderManagerSDL::spawnPowerFx(FxChannel& fx, const CourtView& v)
{
	auto rnd = [](float lo, float hi) { return lo + (hi - lo) * (std::rand() % 1000) / 1000.f; };
	for (int i = 0; i < v.blobs && i < 4; ++i)
	{
		const team::PowerState& ps = v.blobPowerState[i];
		const bool fresh = ps.fxAge <= 3 && (ps.fxAge < fx.lastAge[i] || ps.fx != fx.lastFx[i]);
		fx.lastAge[i] = ps.fxAge;
		fx.lastFx[i] = ps.fx;
		if (!fresh)
			continue;
		const Vector2 pos = v.blobPos[i];
		const Vector2 feet(pos.x, pos.y + 44);
		const float k = team::powerSize(v.blobPower[i]);
		switch (ps.fx)
		{
			case team::FX_AIRJUMP:
			{
				// a burst of air pushed down, a shock wave under the feet, glowing afterimages
				for (int n = 0; n < 30; ++n)
				{
					Particle q; q.kind = P_STREAK;
					const float a = 1.5708f + rnd(-1.1f, 1.1f), sp = rnd(6, 13);
					q.pos = feet + Vector2(rnd(-10, 10), 0);
					q.vel = Vector2(std::cos(a) * sp, std::sin(a) * sp);
					q.maxLife = rnd(10, 18); q.size = rnd(5, 9); q.drag = 0.88f;
					q.col = Color(230, 250, 255); q.col2 = Color(0, 140, 255); q.additive = true;
					fx.parts.push_back(q);
				}
				for (int n = 0; n < 12; ++n)
				{
					Particle q; q.kind = P_SMOKE;
					q.pos = feet + Vector2(rnd(-25, 25), rnd(0, 8));
					q.vel = Vector2(rnd(-3.5f, 3.5f), rnd(0.5f, 2.5f));
					q.maxLife = rnd(18, 28); q.size = rnd(20, 32); q.grow = 1.2f;
					q.col = Color(240, 250, 255); q.col2 = Color(170, 220, 255);
					fx.parts.push_back(q);
				}
				Ring r; r.pos = feet; r.maxAge = 22; r.radius = 140; r.width = 24; r.col = Color(130, 230, 255);
				r.flat = true; r.additive = true;
				fx.rings.push_back(r);
				Ring r2 = r; r2.maxAge = 12; r2.radius = 60; r2.width = 10; r2.col = Color(255, 255, 255);
				fx.rings.push_back(r2);
				for (int n = 0; n < 4; ++n)
				{
					Afterimage g; g.pos = pos + Vector2(0, n * 9.f); g.blob = i; g.anim = 0; g.sx = 1.18f; g.sy = 0.86f;
					g.col = Color(80, 200, 255); g.maxAge = 10 + n * 3;
					fx.after.push_back(g);
				}
				fx.punch = std::max(fx.punch, 0.012f);
				break;
			}
			case team::FX_ARM:
			{
				// charged up: a burst of electric sparks, a shock wave, the blob flashes white
				for (int n = 0; n < 20; ++n)
				{
					Particle q; q.kind = P_STREAK;
					const float a = rnd(0, 6.283f), sp = rnd(4, 9);
					q.pos = pos + Vector2(std::cos(a) * 25, std::sin(a) * 25);
					q.vel = Vector2(std::cos(a) * sp, std::sin(a) * sp);
					q.maxLife = rnd(8, 14); q.size = rnd(4, 7); q.drag = 0.86f;
					q.col = Color(255, 255, 230); q.col2 = Color(255, 150, 0); q.additive = true;
					fx.parts.push_back(q);
				}
				Ring r; r.pos = pos; r.maxAge = 12; r.radius = 85 * k; r.width = 14; r.col = Color(255, 220, 80); r.additive = true;
				fx.rings.push_back(r);
				fx.armFlash[i] = 5;
				fx.trauma = std::max(fx.trauma, 0.15f);
				break;
			}
			case team::FX_SMASH:
			{
				// the smash: impact frame, flash, heavy shake and a push along the shot, shock waves,
				// sparks thrown along the shot, speed lines, a fire trail
				const Vector2 mid(pos.x, pos.y + 45 - 44.5f * k);
				Vector2 dir = v.ball - mid;
				const float dl = dir.length();
				dir = dl > 0.01f ? dir / dl : Vector2(0, -1);
				fx.impact = 3;
				fx.impactBlob = i;
				fx.flash = 1.f;
				fx.trauma = 1.f;
				fx.kick = dir * 14.f;
				fx.punch = 0.05f;
				fx.trailFrames = 60;
				fx.ballTrail.clear();
				for (int n = 0; n < 46; ++n)
				{
					Particle q; q.kind = P_STREAK;
					const bool along = n < 30;
					const float base = std::atan2(dir.y, dir.x);
					const float a = along ? base + rnd(-0.7f, 0.7f) : rnd(0, 6.283f);
					const float sp = along ? rnd(8, 18) : rnd(4, 10);
					q.pos = v.ball;
					q.vel = Vector2(std::cos(a) * sp, std::sin(a) * sp);
					q.maxLife = rnd(14, 28); q.size = rnd(5, 10); q.gravity = 0.18f; q.drag = 0.92f;
					q.col = Color(255, 255, 220); q.col2 = Color(255, 70, 0); q.additive = true;
					fx.parts.push_back(q);
				}
				for (int n = 0; n < 10; ++n)
				{
					Particle q; q.kind = P_SMOKE;
					q.pos = v.ball + Vector2(rnd(-15, 15), rnd(-15, 15));
					q.vel = Vector2(rnd(-2, 2), rnd(-2, 2));
					q.maxLife = rnd(20, 32); q.size = rnd(40, 60); q.grow = 1.5f;
					q.col = Color(255, 200, 80); q.col2 = Color(120, 60, 40);
					fx.parts.push_back(q);
				}
				Ring a; a.pos = v.ball; a.maxAge = 14; a.radius = 140; a.width = 26; a.col = Color(255, 255, 230); a.additive = true;
				Ring b = a; b.maxAge = 26; b.radius = 230; b.width = 34; b.col = Color(255, 130, 20); b.additive = false;
				Ring c = a; c.maxAge = 28; c.radius = 300; c.width = 20; c.col = Color(255, 200, 80);
				fx.rings.push_back(a);
				fx.rings.push_back(b);
				fx.rings.push_back(c);
				SpeedLines s; s.pos = v.ball;
				for (int m = 0; m < 28; ++m) { s.ang[m] = rnd(0, 6.283f); s.len[m] = rnd(60, 160); }
				fx.lines.push_back(s);
				break;
			}
			case team::FX_FIZZLE:
			{
				// pressed too early: the charge dies with a few falling sparks and smoke
				for (int n = 0; n < 12; ++n)
				{
					Particle q; q.kind = P_SMOKE;
					q.pos = pos + Vector2(rnd(-22, 22), rnd(-30, 0));
					q.vel = Vector2(rnd(-0.6f, 0.6f), rnd(-2.4f, -0.8f));
					q.maxLife = rnd(25, 40); q.size = rnd(18, 30); q.grow = 0.7f;
					q.col = Color(110, 100, 100); q.col2 = Color(60, 60, 60);
					fx.parts.push_back(q);
				}
				for (int n = 0; n < 8; ++n)
				{
					Particle q; q.kind = P_STREAK;
					q.pos = pos + Vector2(rnd(-25, 25), rnd(-25, 5));
					q.vel = Vector2(rnd(-2, 2), rnd(-3, 0));
					q.maxLife = rnd(14, 22); q.size = rnd(3, 5); q.gravity = 0.35f;
					q.col = Color(255, 200, 80); q.col2 = Color(90, 30, 0); q.additive = true;
					fx.parts.push_back(q);
				}
				break;
			}
			case team::FX_LAND:
			{
				// a plain koloss landing: a puff of sand, nothing shakes
				for (int n = 0; n < 8; ++n)
				{
					Particle q; q.kind = P_SMOKE;
					const float dir = n % 2 ? 1.f : -1.f;
					q.pos = feet + Vector2(dir * rnd(10, 35), rnd(-6, 2));
					q.vel = Vector2(dir * rnd(1.f, 3.f), rnd(-1.f, 0.f));
					q.maxLife = rnd(16, 24); q.size = rnd(18, 28); q.grow = 0.8f; q.drag = 0.92f;
					q.col = Color(200, 165, 115); q.col2 = Color(230, 215, 180);
					fx.parts.push_back(q);
				}
				break;
			}
			case team::FX_HEAVY:
			{
				// a heavy ball received: it slams into the blob, rock and dust burst off the ball
				Vector2 dir = v.ball - pos;
				const float dl = dir.length();
				dir = dl > 0.01f ? dir / dl : Vector2(0, -1);
				fx.trauma = std::max(fx.trauma, 0.35f);
				fx.kick = fx.kick - dir * 6.f;
				for (int n = 0; n < 14; ++n)
				{
					Particle q; q.kind = P_CHUNK;
					const float a = rnd(0, 6.283f), sp = rnd(3, 8);
					q.pos = v.ball;
					q.vel = Vector2(std::cos(a) * sp, std::sin(a) * sp - 2);
					q.maxLife = rnd(22, 36); q.size = rnd(4, 8); q.gravity = 0.45f; q.drag = 0.97f;
					q.floor = GROUND_PLANE_HEIGHT_MAX - 2;
					q.col = n % 2 ? Color(90, 70, 60) : Color(140, 110, 80); q.col2 = q.col;
					fx.parts.push_back(q);
				}
				for (int n = 0; n < 10; ++n)
				{
					Particle q; q.kind = P_SMOKE;
					q.pos = v.ball + Vector2(rnd(-15, 15), rnd(-15, 15));
					q.vel = Vector2(rnd(-2.5f, 2.5f), rnd(-2.5f, 1.f));
					q.maxLife = rnd(20, 30); q.size = rnd(30, 46); q.grow = 1.2f;
					q.col = Color(80, 60, 70); q.col2 = Color(150, 140, 140);
					fx.parts.push_back(q);
				}
				Ring r; r.pos = v.ball; r.maxAge = 18; r.radius = 120; r.width = 22; r.col = Color(70, 40, 60);
				fx.rings.push_back(r);
				Ring r2 = r; r2.maxAge = 12; r2.radius = 80; r2.width = 12; r2.col = Color(255, 190, 120); r2.additive = true;
				fx.rings.push_back(r2);
				break;
			}
			case team::FX_STOMP:
			{
				// the stomp lands: the ground cracks, sand flies, a shock wave runs along the ground
				fx.trauma = std::max(fx.trauma, 0.55f);
				fx.kick = fx.kick + Vector2(0, 9);
				fx.punch = std::max(fx.punch, 0.015f);
				for (int n = 0; n < 22; ++n)
				{
					// lumps of sand thrown up, bouncing back
					Particle q; q.kind = P_CHUNK;
					const float dir = n % 2 ? 1.f : -1.f;
					q.pos = feet + Vector2(dir * rnd(5, 40), -2);
					q.vel = Vector2(dir * rnd(1.5f, 7.f), rnd(-11, -5));
					q.maxLife = rnd(30, 46); q.size = rnd(5, 10); q.gravity = 0.6f; q.drag = 0.98f;
					q.floor = feet.y + 2;
					q.col = n % 3 ? Color(170, 130, 70) : Color(110, 80, 40); q.col2 = q.col;
					fx.parts.push_back(q);
				}
				for (int n = 0; n < 26; ++n)
				{
					// dust clouds rolling out to both sides, darker than the sand so they show on it
					Particle q; q.kind = P_SMOKE;
					const float dir = n % 2 ? 1.f : -1.f;
					q.pos = feet + Vector2(dir * rnd(10, 50), rnd(-14, 2));
					q.vel = Vector2(dir * rnd(2.5f, 9.f), rnd(-3.f, -0.3f));
					q.maxLife = rnd(30, 48); q.size = rnd(34, 56); q.grow = 1.3f; q.drag = 0.92f;
					q.col = Color(190, 150, 95); q.col2 = Color(225, 205, 165);
					fx.parts.push_back(q);
				}
				for (int n = 0; n < 6; ++n)
				{
					// a column of dust straight up
					Particle q; q.kind = P_SMOKE;
					q.pos = feet + Vector2(rnd(-20, 20), -10);
					q.vel = Vector2(rnd(-0.8f, 0.8f), rnd(-4.f, -2.f));
					q.maxLife = rnd(26, 36); q.size = rnd(30, 44); q.grow = 1.1f; q.drag = 0.93f;
					q.col = Color(200, 165, 110); q.col2 = Color(230, 215, 180);
					fx.parts.push_back(q);
				}
				Ring r; r.pos = feet; r.maxAge = 26; r.radius = 190; r.width = 30; r.col = Color(120, 85, 40); r.flat = true;
				fx.rings.push_back(r);
				Ring r2 = r; r2.maxAge = 18; r2.radius = 150; r2.width = 14; r2.col = Color(255, 245, 210); r2.additive = true;
				fx.rings.push_back(r2);
				for (int c = 0; c < 6; ++c)
				{
					// cracks in the ground, running out from the feet
					Crack cr;
					const float dir = c % 2 ? 1.f : -1.f;
					Vector2 p = feet + Vector2(dir * rnd(0, 12), rnd(-1, 4));
					const float drift = rnd(-1.5f, 2.5f);
					for (int m = 0; m < 6; ++m)
					{
						cr.p[m] = p;
						p = p + Vector2(dir * rnd(9, 20), drift + rnd(-2.5f, 2.5f));
					}
					fx.cracks.push_back(cr);
				}
				if (fx.cracks.size() > 18) fx.cracks.erase(fx.cracks.begin(), fx.cracks.begin() + 6);
				break;
			}
			default:
				break;
		}
	}
	if (fx.parts.size() > 700)
		fx.parts.erase(fx.parts.begin(), fx.parts.begin() + (fx.parts.size() - 700));
	if (fx.after.size() > 24)
		fx.after.erase(fx.after.begin(), fx.after.begin() + (fx.after.size() - 24));
}
