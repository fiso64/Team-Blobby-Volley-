#pragma once

#include <string>

class SoundManager;

/// the ambience (data/sounds/amb_*.wav, crowd_*.wav, made by tools/ambiencesounds.py), what the background shows
/// (setBackground): at the palm beach (strand2, and any other) the sea and gulls now and then, no one there; at the
/// stadium (strand1) its crowd: murmuring in the menus, in a match caught up by a long rally or a big moment (a power
/// hit, a great save), cheering the points, roaring the match won; on the lineup's dark stage (any background) the
/// stage's own sound before the fight. Owned by the app, so it goes on across the states; a state tells it each
/// frame what it shows (inMatch, lineup) and a match what happens in it. All of it under the ambience volume
/// (SoundManager::setAmbience), the loops gliding to their levels.
class Ambience
{
public:
	explicit Ambience(SoundManager& sound);

	/// this frame shows a match (or its finale): the crowd is there
	void inMatch() { mMatchFrame = true; }
	/// this frame shows the lineup (the build-up to a match, on its dark stage): the stage's sound
	void lineup() { mLineupFrame = true; }
	/// the background shown in the menus and the matches (its file name): the stadium's crowd or the beach
	void setBackground(const std::string& file);
	/// this frame shows the main menu's own pictures: how much of the stadium (0 the palm beach .. 1;
	/// RenderManager::menuStadium; below 0 the background chosen)
	void menu(float stadium) { mMenuFrame = stadium; }
	/// a touch of the ball: incoming its speed before it, receive: from the other side (a hard ball saved is a big
	/// moment); pan where it is (SoundManager::panOf)
	void touch(float incoming, bool receive);
	/// a big moment (0 .. 1: a three-orb smash 1): the crowd surges up for a few seconds
	void moment(float strength);
	/// a point (after a long rally or a big moment: a roar), the match won
	void point();
	void win();

	/// once a frame (BlobbyApp::step)
	void step();

private:
	SoundManager& mSound;
	bool mMatchFrame = false, mLineupFrame = false;
	bool mMatch = false, mLineup = false;
	bool mStadium = false;
	float mMenuFrame = -1.f;
	unsigned mBeach = 0, mCrowd = 0, mCrowdUp = 0, mStage = 0;
	float mBeachLevel = -1, mCrowdLevel = -1, mUpLevel = -1, mStageLevel = -1;
	int mTouches = 0;           // in this rally
	float mSurge = 0;           // a big moment's surge, dying away
	unsigned mLastMoment = 0;   // ms
	unsigned mLastCheer = 0;
	unsigned mLastTick = 0;
	unsigned mNextGull = 0;
	unsigned mGull = 0;

	void loop(unsigned& id, const char* file, float level, float& last);
};
