/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#include <hltypes/harray.h>
#include <hltypes/hltypesUtil.h>
#include <hltypes/hstring.h>
#include <xal/AudioManager.h>
#include <xal/Player.h>
#include <xal/xal.h>

#include "xalutil/ParallelSoundManager.h"

namespace xal
{
	ParallelSoundManager::ParallelSoundManager(float fadeTime) :
		fadeTime(fadeTime)
	{
	}
	
	ParallelSoundManager::~ParallelSoundManager()
	{
		this->clear();
	}
	
	harray<hstr> ParallelSoundManager::getPlayingSounds() const
	{
		return this->players.mapped<hstr>([](xal::Player* player) { return player->getName(); });
	}

	void ParallelSoundManager::stopSoundsWithPrefix(chstr prefix)
	{
		harray<Player*> removeList;
		for (Player* player : this->players)
		{
			if (player->getName().startsWith(prefix))
			{
				xal::manager->destroyPlayer(player);
				removeList += player;
			}
		}
		this->players -= removeList;
	}
	
	void ParallelSoundManager::queueSound(chstr name)
	{
		this->soundQueue += name;
	}

	void ParallelSoundManager::removeSound(chstr name)
	{
		bool found = false;
		harray<hstr> queue;
		for (Player* player : this->players)
		{
			if (player->getName() == name)
			{
				found = true;
			}
			else if (player->isPlaying())
			{
				queue += player->getName();
			}
		}
		if (found)
		{
			this->updateList(queue);
		}
	}

	void ParallelSoundManager::updateList()
	{
		this->updateList(this->soundQueue);
		this->soundQueue.clear();
	}

	void ParallelSoundManager::updateList(harray<hstr> names)
	{
		harray<Player*> removeList;
		for (Player* player : this->players)
		{
			if (names.has(player->getName()))
			{
				names -= player->getName();
				if (!player->isPlaying())
				{
					player->play(this->fadeTime, true);
				}
			}
			else if (player->isPlaying())
			{
				player->pause(this->fadeTime);
			}
			else
			{
				xal::manager->destroyPlayer(player);
				removeList += player;
			}
		}
		this->players -= removeList;
		for (chstr name : names)
		{
			Player* player = xal::manager->createPlayer(name);
			player->play(this->fadeTime, true);
			this->players += player;
		}
	}
	
	void ParallelSoundManager::playAll()
	{
		this->players.each([this](Player* player) { player->play(this->fadeTime, true); });
	}
	
	void ParallelSoundManager::stopAll()
	{
		this->clear();
	}
	
	void ParallelSoundManager::pauseAll()
	{
		this->players.each([this](Player* player) { player->pause(this->fadeTime); });
	}

	void ParallelSoundManager::clear()
	{
		this->players.each([](Player* player) { xal::manager->destroyPlayer(player); });
		this->players.clear();
		this->soundQueue.clear();
	}
	
}
