/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#include <hltypes/harray.h>
#include <hltypes/hexception.h>

#include "xalutil/MultiPlaylist.h"
#include "xalutil/Playlist.h"

namespace xal
{
	MultiPlaylist::MultiPlaylist()
	{
	}
	
	MultiPlaylist::~MultiPlaylist()
	{
		this->clear();
	}

	float MultiPlaylist::getGain() const
	{
		return (this->playlists.size() > 0 ? this->playlists.first()->getGain() : 1.0f);
	}

	void MultiPlaylist::setGain(float value)
	{
		this->playlists.each([value](Playlist* playlist) { playlist->setGain(value); });
	}

	float MultiPlaylist::getPitch() const
	{
		return (this->playlists.size() > 0 ? this->playlists.first()->getPitch() : 1.0f);
	}

	void MultiPlaylist::setPitch(float value)
	{
		this->playlists.each([value](Playlist* playlist) { playlist->setPitch(value); });
	}

	bool MultiPlaylist::isEnabled() const
	{
		return this->playlists.matchesAll([](Playlist* playlist) { return playlist->isEnabled(); });
	}

	void MultiPlaylist::setEnabled(bool value)
	{
		this->playlists.each([value](Playlist* playlist) { playlist->setEnabled(value); });
	}

	bool MultiPlaylist::isPlaying() const
	{
		return this->playlists.matchesAll([](Playlist* playlist) { return playlist->isPlaying(); });
	}

	bool MultiPlaylist::isPaused() const
	{
		return this->playlists.matchesAll([](Playlist* playlist) { return playlist->isPaused(); });
	}

	void MultiPlaylist::registerPlaylist(Playlist* playlist)
	{
		if (this->playlists.has(playlist))
		{
			throw Exception("Playlist was already registered!");
		}
		this->playlists += playlist;
	}

	void MultiPlaylist::unregisterPlaylist(Playlist* playlist)
	{
		if (!this->playlists.has(playlist))
		{
			throw Exception("Playlist has not been registered!");
		}
		this->playlists -= playlist;
	}

	void MultiPlaylist::clear()
	{
		this->stop();
		this->playlists.deleteEach();
	}

	void MultiPlaylist::update()
	{
		this->playlists.each([](Playlist* playlist) { playlist->update(); });
	}

	void MultiPlaylist::play(float fadeTime)
	{
		this->playlists.each([fadeTime](Playlist* playlist) { playlist->play(fadeTime); });
	}

	void MultiPlaylist::stop(float fadeTime)
	{
		this->playlists.each([fadeTime](Playlist* playlist) { playlist->stop(fadeTime); });
	}

	void MultiPlaylist::pause(float fadeTime)
	{
		this->playlists.each([fadeTime](Playlist* playlist) { playlist->pause(fadeTime); });
	}

	void MultiPlaylist::shuffle()
	{
		this->playlists.each([](Playlist* playlist) { playlist->shuffle(); });
	}

	void MultiPlaylist::reset()
	{
		this->playlists.each([](Playlist* playlist) { playlist->reset(); });
	}

}
