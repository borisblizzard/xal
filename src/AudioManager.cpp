/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#include <functional>

#include <hltypes/harray.h>
#include <hltypes/hexception.h>
#include <hltypes/hfile.h>
#include <hltypes/hlog.h>
#include <hltypes/hltypesUtil.h>
#include <hltypes/hmap.h>
#include <hltypes/hrdir.h>
#include <hltypes/hresource.h>
#include <hltypes/hstring.h>
#include <hltypes/hthread.h>

#include "xal/AudioManager.h"
#include "xal/Category.h"
#include "xal/Player.h"
#include "xal/Sound.h"
#include "xal/xal.h"

#include "audiosystems/NoAudio/NoAudio_AudioManager.h"
#include "Buffer.h"
#include "BufferAsync.h"
#include "Source.h"
#ifdef _FORMAT_FLAC
#include "audiosources/FLAC_Source.h"
#endif
#ifdef _FORMAT_OGG
#include "audiosources/OGG_Source.h"
#endif
#ifdef _FORMAT_SPX
#include "audiosources/SPX_Source.h"
#endif
#ifdef _FORMAT_WAV
#include "audiosources/WAV_Source.h"
#endif

namespace xal
{
	/// @brief A format of the build: its value, the extension of its files and the Source that decodes them.
	class _SupportedFormat
	{
	public:
		Format format = Format::Unknown;
		hstr extension;
		std::function<Source*(chstr, SourceMode, BufferMode)> createSource = nullptr;

	};

	template <typename T>
	static Source* _makeSource(chstr filename, SourceMode sourceMode, BufferMode bufferMode)
	{
		return new T(filename, sourceMode, bufferMode);
	}

	static hstr _findFileWithExtensions(chstr filename, const harray<hstr>& extensions)
	{
		for (chstr extension : extensions)
		{
			hstr name = hdbase::systemize(filename + extension);
			if (hresource::exists(name))
			{
				return name;
			}
		}
		return "";
	}

	AudioManager* manager = nullptr;

	/// @note findAudioFile() tries the extensions in this order.
	static harray<_SupportedFormat> supportedFormats =
	{
#ifdef _FORMAT_FLAC
		{ Format::FLAC, ".flac", &_makeSource<FLAC_Source> },
#endif
#ifdef _FORMAT_M4A
		{ Format::M4A, ".m4a", &_makeSource<Source> },
#endif
#ifdef _FORMAT_OGG
		{ Format::OGG, ".ogg", &_makeSource<OGG_Source> },
#endif
#ifdef _FORMAT_SPX
		{ Format::SPX, ".spx", &_makeSource<SPX_Source> },
#endif
#ifdef _FORMAT_WAV
		{ Format::WAV, ".wav", &_makeSource<WAV_Source> },
#endif
	};

	AudioManager::AudioManager(void* backendId, bool threaded, float updateTime, chstr deviceName) :
		backendId(backendId),
		deviceName(deviceName),
		updateTime(updateTime)
	{
		for (_SupportedFormat const& supportedFormat : supportedFormats)
		{
			this->extensions += supportedFormat.extension;
		}
		if (threaded)
		{
			this->thread = new hthread([](hthread* thread) { AudioManager::_update(thread); }, "XAL update");
		}
	}

	AudioManager::~AudioManager()
	{
		if (this->thread != nullptr)
		{
			delete this->thread;
		}
	}

	void AudioManager::init()
	{
		std::scoped_lock lock(this->mutex);
		if (this->thread != nullptr)
		{
			this->_startThreading();
		}
	}

	void AudioManager::_startThreading()
	{
		hlog::write(logTag, "Starting audio update thread.");
		this->threadRunning = true;
		this->thread->start();
	}

	void AudioManager::clear()
	{
		std::unique_lock lock(this->mutex);
		if (this->threadRunning)
		{
			hlog::write(logTag, "Stopping audio update thread.");
			this->threadRunning = false;
			lock.unlock();
			this->thread->join();
			lock.lock();
		}
		if (this->thread != nullptr)
		{
			delete this->thread;
			this->thread = nullptr;
		}
		this->_update(0.0f);
		for (Player* player : this->players)
		{
			player->_stop();
			delete player;
		}
		this->players.clear();
		this->managedPlayers.clear();
		this->sounds.each([](chstr key, Sound* sound) { delete sound; });
		this->sounds.clear();
		this->localizedFilenames.clear();
		this->categories.each([](chstr key, Category* category) { delete category; });
		this->categories.clear();
		// no Buffer is left at this point, the async loading threads only have to finish what they were doing
		BufferAsync::waitForThreads();
	}

	float AudioManager::getGlobalGain()
	{
		std::scoped_lock lock(this->mutex);
		return this->_getGlobalGain();
	}
	
	float AudioManager::_getGlobalGain() const
	{
		float result = this->globalGain;
		if (this->_isGlobalGainFading())
		{
			result += (this->globalGainFadeTarget - this->globalGain) * this->globalGainFadeTime;
		}
		return result;
	}

	float AudioManager::getGlobalGainFadeTarget()
	{
		std::scoped_lock lock(this->mutex);
		return this->_getGlobalGainFadeTarget();
	}

	float AudioManager::_getGlobalGainFadeTarget() const
	{
		return this->globalGainFadeTarget;
	}

	void AudioManager::setGlobalGain(float value)
	{
		std::scoped_lock lock(this->mutex);
		this->_setGlobalGain(value);
	}

	void AudioManager::_setGlobalGain(float value)
	{
		this->globalGain = value;
		this->globalGainFadeTarget = -1.0f;
		this->globalGainFadeSpeed = -1.0f;
		this->globalGainFadeTime = 0.0f;
		this->players.each([](Player* player) { player->_systemUpdateGain(); });
	}

	harray<Player*> AudioManager::getPlayers()
	{
		std::scoped_lock lock(this->mutex);
		return this->_getPlayers();
	}

	harray<Player*> AudioManager::_getPlayers() const
	{
		return (this->players - this->managedPlayers);
	}

	hmap<hstr, Sound*> AudioManager::getSounds()
	{
		std::scoped_lock lock(this->mutex);
		return this->_getSounds();
	}

	hmap<hstr, Sound*> AudioManager::_getSounds() const
	{
		return this->sounds;
	}

	bool AudioManager::isGlobalGainFading()
	{
		std::scoped_lock lock(this->mutex);
		return this->_isGlobalGainFading();
	}

	bool AudioManager::_isGlobalGainFading() const
	{
		return (this->globalGainFadeTarget >= 0.0f && this->globalGainFadeSpeed > 0.0f);
	}

	bool AudioManager::_isAnyFading() const
	{
		return this->players.matchesAny([](Player* player) { return player->_isFading(); });
	}

	void AudioManager::_update(hthread* thread)
	{
		std::unique_lock lock(xal::manager->mutex);
		int64_t lastTime = htickCount();
		while (xal::manager->thread != nullptr && xal::manager->threadRunning)
		{
			// the time that really passed is used, because sleeping usually takes longer than requested (e.g. on Windows)
			int64_t time = htickCount();
			float timeDelta = (float)(time - lastTime) * 0.001f;
			xal::manager->_update(timeDelta);
			lastTime = time;
			lock.unlock();
			xal::manager->_updateSystem(timeDelta);
			hthread::sleep(xal::manager->updateTime * 1000.0f);
			lock.lock();
		}
	}

	void AudioManager::update(float timeDelta)
	{
		std::unique_lock lock(this->mutex);
		if (!this->isThreaded())
		{
			this->_update(timeDelta);
			lock.unlock();
			this->_updateSystem(timeDelta);
		}
	}

	void AudioManager::_update(float timeDelta)
	{
		if (!this->suspended)
		{
			// update fading
			bool gainFading = false;
			if (timeDelta > 0.0f)
			{
				if (this->_isGlobalGainFading())
				{
					gainFading = true;
					this->globalGainFadeTime += this->globalGainFadeSpeed * timeDelta;
					if (this->globalGainFadeTime >= 1.0f)
					{
						this->globalGain = this->globalGainFadeTarget;
						this->globalGainFadeTarget = -1.0f;
						this->globalGainFadeSpeed = -1.0f;
						this->globalGainFadeTime = 0.0f;
					}
				}
				for (auto const& [key, category] : this->categories)
				{
					if (category->_isGainFading())
					{
						gainFading = true;
						category->_update(timeDelta);
					}
				}
			}
			// player update
			for (Player* player : this->players)
			{
				if (gainFading && !player->_isFading()) // because if _isFading() is true, _systemUpdateGain() will be called internally by _update()
				{
					player->_systemUpdateGain();
				}
				player->_update(timeDelta);
				if (player->playDelay <= 0.0f && player->_isAsyncPlayQueued())
				{
					player->_play(player->playFadeTime, player->looping, player->playOffset);
				}
			}
			// creating a copy, because _destroyManagedPlayer alters managedPlayers
			harray<Player*> managedPlayers = this->managedPlayers;
			for (Player* player : managedPlayers)
			{
				if (!player->_isAsyncPlayQueued() && !player->_isPlaying() && !player->_isFadingOut())
				{
					this->_destroyManagedPlayer(player);
				}
			}
			for (Buffer* buffer : this->buffers)
			{
				buffer->_update(timeDelta);
			}
		}
		else if (this->suspendResumeFadeTime > 0.0f && this->thread != nullptr)
		{
			// fade update when suspending
			for (Player* player : this->players)
			{
				player->_systemUpdateGain();
				player->_update(timeDelta);
			}
		}
	}

	Category* AudioManager::createCategory(chstr name, BufferMode bufferMode, SourceMode sourceMode)
	{
		std::scoped_lock lock(this->mutex);
		return this->_createCategory(name, bufferMode, sourceMode);
	}

	Category* AudioManager::_createCategory(chstr name, BufferMode bufferMode, SourceMode sourceMode)
	{
		if (!this->categories.hasKey(name))
		{
			this->categories[name] = new Category(name, bufferMode, sourceMode);
		}
		return this->categories[name];
	}

	Category* AudioManager::getCategory(chstr name)
	{
		std::scoped_lock lock(this->mutex);
		return this->_getCategory(name);
	}

	Category* AudioManager::_getCategory(chstr name) const
	{
		if (!this->categories.hasKey(name))
		{
			throw Exception("Audio Manager: Category '" + name + "' does not exist!");
		}
		return this->categories.tryGet(name, nullptr);
	}

	bool AudioManager::hasCategory(chstr name)
	{
		std::scoped_lock lock(this->mutex);
		return this->_hasCategory(name);
	}

	bool AudioManager::_hasCategory(chstr name) const
	{
		return this->categories.hasKey(name);
	}

	Sound* AudioManager::createSound(chstr filename, chstr categoryName, chstr prefix)
	{
		std::scoped_lock lock(this->mutex);
		return this->_createSound(filename, categoryName, prefix);
	}

	Sound* AudioManager::_createSound(chstr filename, chstr categoryName, chstr prefix)
	{
		Category* category = this->_getCategory(categoryName);
		Sound* sound = new Sound(filename, category, prefix);
		if (sound->getFormat() == Format::Unknown || this->sounds.hasKey(sound->getName()))
		{
			delete sound;
			return nullptr;
		}
		this->sounds[sound->getName()] = sound;
		return sound;
	}

	Sound* AudioManager::createSound(chstr name, chstr categoryName, unsigned char* data, int size, int channels, int samplingRate, int bitsPerSample)
	{
		std::scoped_lock lock(this->mutex);
		return this->_createSound(name, categoryName, data, size, channels, samplingRate, bitsPerSample);
	}

	Sound* AudioManager::_createSound(chstr name, chstr categoryName, unsigned char* data, int size, int channels, int samplingRate, int bitsPerSample)
	{
		Category* category = this->_getCategory(categoryName);
		Sound* sound = new Sound(name, category, data, size, channels, samplingRate, bitsPerSample);
		if (sound->getFormat() == Format::Unknown || this->sounds.hasKey(sound->getName()))
		{
			delete sound;
			return nullptr;
		}
		this->sounds[sound->getName()] = sound;
		return sound;
	}

	Sound* AudioManager::getSound(chstr name)
	{
		std::scoped_lock lock(this->mutex);
		return this->_getSound(name);
	}

	Sound* AudioManager::_getSound(chstr name) const
	{
		if (!this->sounds.hasKey(name))
		{
			throw Exception("Audio Manager: Sound '" + name + "' does not exist!");
		}
		return this->sounds.tryGet(name, nullptr);
	}

	bool AudioManager::hasSound(chstr name)
	{
		std::scoped_lock lock(this->mutex);
		return this->_hasSound(name);
	}

	bool AudioManager::_hasSound(chstr name) const
	{
		return this->sounds.hasKey(name);
	}

	void AudioManager::destroySound(Sound* sound)
	{
		std::scoped_lock lock(this->mutex);
		this->_destroySound(sound);
	}
	
	void AudioManager::_destroySound(Sound* sound)
	{
		harray<Player*> managedPlayers = this->managedPlayers; // making a copy, because this->managedPlayers will change
		for (Player* player : managedPlayers)
		{
			if (player->getSound() == sound)
			{
				this->_destroyManagedPlayer(player);
			}
		}
		for (Player* player : this->players)
		{
			if (player->getSound() == sound)
			{
				throw Exception("Audio Manager: Sounds cannot be destroyed (there are one or more manually created players that haven't been destroyed): " + sound->getName());
			}
		}
		hlog::write(logTag, "Destroying sound: " + sound->getName());
		this->sounds.removeKey(sound->getName());
		this->localizedFilenames.removeKey(sound->getName());
		delete sound;
	}
	
	void AudioManager::destroySoundsWithPrefix(chstr prefix)
	{
		std::scoped_lock lock(this->mutex);
		this->_destroySoundsWithPrefix(prefix);
	}

	void AudioManager::_destroySoundsWithPrefix(chstr prefix)
	{
		hlog::write(logTag, "Destroying sounds with prefix: " + prefix);
		harray<hstr> keys = this->sounds.keys();
		// creating a copy, because _destroyManagedPlayer alters managedPlayers
		harray<Sound*> destroySounds;
		for (chstr key : keys)
		{
			if (key.startsWith(prefix))
			{
				destroySounds += this->sounds[key];
			}
		}
		harray<hstr> manualSoundNames;
		for (Sound* sound : destroySounds)
		{
			harray<Player*> managedPlayers = this->managedPlayers; // making a copy, because this->managedPlayers will change
			for (Player* player : managedPlayers)
			{
				if (player->getSound() == sound)
				{
					this->_destroyManagedPlayer(player);
				}
			}
			bool manual = false;
			for (Player* player : this->players)
			{
				if (player->getSound() == sound)
				{
					manualSoundNames += sound->getName();
					manual = true;
					break;
				}
			}
			if (!manual)
			{
				this->sounds.removeValue(sound);
				this->localizedFilenames.removeKey(sound->getName());
				delete sound;
			}
		}
		if (manualSoundNames.size() > 0)
		{
			throw Exception("Audio Manager: Following sounds cannot be destroyed (there are one or more manually created players that haven't been destroyed): " + manualSoundNames.joined(", "));
		}
	}

	harray<hstr> AudioManager::createSoundsFromPath(chstr path, chstr prefix)
	{
		std::scoped_lock lock(this->mutex);
		return this->_createSoundsFromPath(path, prefix);
	}

	harray<hstr> AudioManager::_createSoundsFromPath(chstr path, chstr prefix)
	{
		harray<hstr> result;
		harray<hstr> dirs = hrdir::directories(path, true);
		for (chstr dir : dirs)
		{
			result += this->_createSoundsFromPath(dir, hrdir::baseName(dir), prefix);
		}
		return result;
	}

	harray<hstr> AudioManager::createSoundsFromPath(chstr path, chstr categoryName, chstr prefix)
	{
		std::scoped_lock lock(this->mutex);
		return this->_createSoundsFromPath(path, categoryName, prefix);
	}

	harray<hstr> AudioManager::_createSoundsFromPath(chstr path, chstr categoryName, chstr prefix)
	{
		this->_createCategory(categoryName, BufferMode::Full, SourceMode::Disk);
		// by base-name and localization
		hmap<hstr, hmap<hstr, hstr>> localizedFiles;
		harray<hstr> supportedLocalizations = xal::getSupportedLocalizations();
		harray<hstr> dirs = hrdir::directories(path, true);
		for (chstr dir : dirs)
		{
			hstr localization = hrdir::baseName(dir);
			if (supportedLocalizations.has(localization))
			{
				harray<hstr> files = hrdir::files(dir, true);
				for (chstr filename : files)
				{
					localizedFiles[hrdir::baseName(filename)][localization] = filename;
				}
			}
		}
		harray<hstr> result;
		harray<hstr> files = hrdir::files(path, true);
		for (chstr filename : files)
		{
			hstr baseName = hrdir::baseName(filename);
			if (localizedFiles.hasKey(baseName))
			{
				localizedFiles[baseName][""] = filename;
			}
			else
			{
				Sound* sound = this->_createSound(filename, categoryName, prefix);
				if (sound != nullptr)
				{
					result += sound->getName();
				}
			}
		}
		for (auto const& [baseName, filenames] : localizedFiles)
		{
			Sound* sound = this->_createSound(this->_findLocalizedFilename(filenames), categoryName, prefix);
			if (sound != nullptr)
			{
				this->localizedFilenames[sound->getName()] = filenames;
				result += sound->getName();
			}
		}
		return result;
	}

	hstr AudioManager::_findLocalizedFilename(const hmap<hstr, hstr>& filenames) const
	{
		hstr localization = xal::getLocalization();
		hstr defaultLocalization = xal::getDefaultLocalization();
		hstr result = filenames.tryGet(localization, "");
		if (result == "")
		{
			result = filenames.tryGet(defaultLocalization, "");
		}
		if (result == "")
		{
			result = filenames.tryGet("", "");
		}
		if (result == "")
		{
			result = filenames.values().first();
			hlog::warnf(logTag, "No audio file for the localization '%s' or the default localization '%s', using: %s",
				localization.cStr(), defaultLocalization.cStr(), result.cStr());
		}
		return result;
	}

	void AudioManager::reloadLocalizedSounds()
	{
		std::scoped_lock lock(this->mutex);
		this->_reloadLocalizedSounds();
	}

	void AudioManager::_reloadLocalizedSounds()
	{
		for (auto const& [name, filenames] : this->localizedFilenames)
		{
			Sound* sound = this->sounds[name];
			hstr filename = this->_findLocalizedFilename(filenames);
			if (sound->getFilename() != filename)
			{
				this->_reloadSound(sound, filename);
			}
		}
	}

	void AudioManager::_reloadSound(Sound* sound, chstr filename)
	{
		hlog::write(logTag, "Reloading sound '" + sound->getName() + "': " + filename);
		harray<Player*> managedPlayers = this->managedPlayers; // making a copy, because this->managedPlayers will change
		for (Player* player : managedPlayers)
		{
			if (player->getSound() == sound)
			{
				this->_destroyManagedPlayer(player);
			}
		}
		// the data of the previous file can only be released once no Player is bound to it anymore
		for (Player* player : this->players)
		{
			if (player->getSound() == sound)
			{
				player->_stop();
				player->_systemReleaseData();
			}
		}
		sound->filename = filename;
		sound->buffer->reload(sound);
		for (Player* player : this->players)
		{
			if (player->getSound() == sound && player->buffer != sound->buffer) // a streamed Player has a Buffer of its own
			{
				player->buffer->reload(sound);
			}
		}
	}

	Player* AudioManager::createPlayer(chstr soundName)
	{
		std::scoped_lock lock(this->mutex);
		return this->_createPlayer(soundName);
	}

	Player* AudioManager::_createPlayer(chstr name)
	{
		if (!this->sounds.hasKey(name))
		{
			throw Exception("Audio Manager: Sound '" + name + "' does not exist!");
		}
		Sound* sound = this->sounds[name];
		Player* player = this->_createSystemPlayer(sound);
		this->players += player;
		return player;
	}

	void AudioManager::destroyPlayer(Player* player)
	{
		std::scoped_lock lock(this->mutex);
		this->_destroyPlayer(player);
	}

	void AudioManager::_destroyPlayer(Player* player)
	{
		player->_stop(); // removes players from suspendedPlayers as well
		this->players -= player;
		delete player;
	}

	Player* AudioManager::_createManagedPlayer(chstr name)
	{
		Player* player = this->_createPlayer(name);
		this->managedPlayers += player;
		return player;
	}

	void AudioManager::_destroyManagedPlayer(Player* player)
	{
		this->managedPlayers -= player;
		this->_destroyPlayer(player);
	}

	Buffer* AudioManager::_createBuffer(Sound* sound)
	{
		Buffer* buffer = new Buffer(sound);
		this->buffers += buffer;
		return buffer;
	}

	Buffer* AudioManager::_createBuffer(Category* category, unsigned char* data, int size, int channels, int samplingRate, int bitsPerSample)
	{
		Buffer* buffer = new Buffer(category, data, size, channels, samplingRate, bitsPerSample);
		this->buffers += buffer;
		return buffer;
	}

	void AudioManager::_destroyBuffer(Buffer* buffer)
	{
		this->buffers -= buffer;
		delete buffer;
	}

	Source* AudioManager::_createSource(chstr filename, SourceMode sourceMode, BufferMode bufferMode, Format format)
	{
		for (_SupportedFormat const& supportedFormat : supportedFormats)
		{
			if (supportedFormat.format == format)
			{
				return supportedFormat.createSource(filename, sourceMode, bufferMode);
			}
		}
		return new Source(filename, sourceMode, bufferMode);
	}

	void AudioManager::play(chstr soundName, float fadeTime, bool looping, float gain, float offset, float delay)
	{
		std::scoped_lock lock(this->mutex);
		this->_play(soundName, fadeTime, looping, gain, offset, delay);
	}

	void AudioManager::_play(chstr soundName, float fadeTime, bool looping, float gain, float offset, float delay)
	{
		if (this->suspended)
		{
			return;
		}
		Player* player = this->_createManagedPlayer(soundName);
		player->_setGain(gain);
		player->_play(fadeTime, looping, offset, delay);
	}

	void AudioManager::playAsync(chstr soundName, float fadeTime, bool looping, float gain, float offset, float delay)
	{
		std::scoped_lock lock(this->mutex);
		this->_playAsync(soundName, fadeTime, looping, gain, offset, delay);
	}

	void AudioManager::_playAsync(chstr soundName, float fadeTime, bool looping, float gain, float offset, float delay)
	{
		if (this->suspended)
		{
			return;
		}
		Player* player = this->_createManagedPlayer(soundName);
		player->_setGain(gain);
		player->_playAsync(fadeTime, looping, offset, delay);
	}

	void AudioManager::stop(chstr soundName, float fadeTime)
	{
		std::scoped_lock lock(this->mutex);
		this->_stop(soundName, fadeTime);
	}

	void AudioManager::_stop(chstr soundName, float fadeTime)
	{
		if (fadeTime == 0.0f)
		{
			// creating a copy, because _destroyManagedPlayer alters managedPlayers
			harray<Player*> managedPlayers = this->managedPlayers;
			for (Player* player : managedPlayers)
			{
				if (player->getSound()->getName() == soundName)
				{
					this->_destroyManagedPlayer(player);
				}
			}
		}
		else
		{
			for (Player* player : this->managedPlayers)
			{
				if (player->getSound()->getName() == soundName)
				{
					player->_stop(fadeTime);
				}
			}
		}
	}

	void AudioManager::stopFirst(chstr name, float fadeTime)
	{
		std::scoped_lock lock(this->mutex);
		this->_stopFirst(name, fadeTime);
	}

	void AudioManager::_stopFirst(chstr soundName, float fadeTime)
	{
		for (Player* player : this->managedPlayers)
		{
			if (player->getSound()->getName() == soundName)
			{
				if (fadeTime <= 0.0f)
				{
					this->_destroyManagedPlayer(player);
				}
				else
				{
					player->_stop(fadeTime);
				}
				break;
			}
		}
	}

	void AudioManager::stopAll(float fadeTime)
	{
		std::scoped_lock lock(this->mutex);
		this->_stopAll(fadeTime);
	}
	
	void AudioManager::_stopAll(float fadeTime)
	{
		// managed players can all be destroyed immediately if there is no fade time
		if (fadeTime <= 0.0f)
		{
			// creating a copy, because _destroyManagedPlayer alters managedPlayers
			harray<Player*> managedPlayers = this->managedPlayers;
			for (Player* player : managedPlayers)
			{
				this->_destroyManagedPlayer(player);
			}
		}
		// includes managed players!
		for (Player* player : this->players)
		{
			player->_stop(fadeTime);
		}
	}
	
	void AudioManager::stopCategory(chstr categoryName, float fadeTime)
	{
		std::scoped_lock lock(this->mutex);
		this->_stopCategory(categoryName, fadeTime);
	}
	
	void AudioManager::_stopCategory(chstr categoryName, float fadeTime)
	{
		fadeTime = hlimitLower(fadeTime, 0.0f);
		Category* category = this->_getCategory(categoryName);
		if (fadeTime == 0.0f)
		{
			// creating a copy, because _destroyManagedPlayer alters managedPlayers
			harray<Player*> managedPlayers = this->managedPlayers;
			for (Player* player : managedPlayers)
			{
				if (player->getCategory() == category)
				{
					this->_destroyManagedPlayer(player);
				}
			}
		}
		for (Player* player : this->players)
		{
			if (player->getCategory() == category)
			{
				player->_stop(fadeTime);
			}
		}
	}

	int AudioManager::getPlayingCount(chstr soundName)
	{
		std::scoped_lock lock(this->mutex);
		return this->_getPlayingCount(soundName);
	}

	int AudioManager::_getPlayingCount(chstr soundName) const
	{
		return this->managedPlayers.count([&soundName](Player* player) { return (player->getSound()->getName() == soundName && player->_isPlaying()); });
	}

	int AudioManager::getFadingCount(chstr soundName)
	{
		std::scoped_lock lock(this->mutex);
		return this->_getFadingCount(soundName);
	}

	int AudioManager::_getFadingCount(chstr soundName) const
	{
		return this->managedPlayers.count([&soundName](Player* player) { return (player->getSound()->getName() == soundName && player->_isFading()); });
	}

	int AudioManager::getFadingInCount(chstr soundName)
	{
		std::scoped_lock lock(this->mutex);
		return this->_getFadingInCount(soundName);
	}

	int AudioManager::_getFadingInCount(chstr soundName) const
	{
		return this->managedPlayers.count([&soundName](Player* player) { return (player->getSound()->getName() == soundName && player->_isFadingIn()); });
	}

	int AudioManager::getFadingOutCount(chstr soundName)
	{
		std::scoped_lock lock(this->mutex);
		return this->_getFadingOutCount(soundName);
	}

	int AudioManager::_getFadingOutCount(chstr soundName) const
	{
		return this->managedPlayers.count([&soundName](Player* player) { return (player->getSound()->getName() == soundName && player->_isFadingOut()); });
	}

	void AudioManager::fadeGlobalGain(float globalGainTarget, float fadeTime)
	{
		std::scoped_lock lock(this->mutex);
		this->_fadeGlobalGain(globalGainTarget, fadeTime);
	}

	void AudioManager::_fadeGlobalGain(float globalGainTarget, float fadeTime)
	{
		if (fadeTime > 0.0f)
		{
			this->globalGainFadeTarget = std::clamp(globalGainTarget, 0.0f, 1.0f);
			this->globalGainFadeTime = 0.0f;
			this->globalGainFadeSpeed = 1.0f / fadeTime;
		}
	}

	void AudioManager::clearMemory()
	{
		std::scoped_lock lock(this->mutex);
		this->_clearMemory();
	}

	void AudioManager::_clearMemory()
	{
		int count = 0;
		for (Buffer* buffer : this->buffers)
		{
			if (buffer->_tryClearMemory())
			{
				count++;
			}
		}
		hlog::debugf(logTag, "Found %d buffers for memory clearing.", count);
	}

	void AudioManager::suspendAudio()
	{
		std::scoped_lock lock(this->mutex);
		this->_suspendAudio();
	}
	
	void AudioManager::_suspendAudio()
	{
		if (!this->suspended)
		{
			hlog::write(logTag, "Suspending XAL.");
			float fadeTime = 0.0f;
			if (this->thread != nullptr) // only allow when update thread is not on main thread which can actually properly update this value
			{
				fadeTime = this->suspendResumeFadeTime;
			}
			for (Player* player : this->players)
			{
				if (player->_isFadingOut())
				{
					player->paused ? player->_pause(fadeTime) : player->_stop(fadeTime);
				}
				else if (player->_systemIsPlaying()) // a Player that only has an async or delayed play queued isn't paused, the play stays queued and is started after the resume
				{
					player->_pause(fadeTime);
					this->suspendedPlayers += player;
				}
			}
			this->_suspendSystem();
			this->suspended = true;
		}
	}

	void AudioManager::resumeAudio()
	{
		std::scoped_lock lock(this->mutex);
		this->_resumeAudio();
	}

	void AudioManager::_resumeAudio()
	{
		if (this->suspended)
		{
			hlog::write(logTag, "Resuming XAL.");
			this->suspended = false;
			this->_resumeSystem();
			float fadeTime = 0.0f;
			if (this->thread != nullptr) // only allow when update thread is not on main thread which can actually properly update this value
			{
				fadeTime = this->suspendResumeFadeTime;
			}
			for (Player* player : this->suspendedPlayers)
			{
				player->_play(fadeTime, player->looping, player->playOffset, player->playDelay);
			}
			this->suspendedPlayers.clear();
		}
	}

	void AudioManager::_convertStream(Source* source, hstream& stream)
	{
		this->_convertStream(source->getFilename(), source->getChannels(), source->getSamplingRate(), source->getBitsPerSample(), stream);
	}

	void AudioManager::_convertStream(chstr logicalName, int channels, int samplingRate, int bitsPerSample, hstream& stream)
	{
	}

	void AudioManager::_suspendSystem()
	{
	}

	void AudioManager::_resumeSystem()
	{
	}

	void AudioManager::_updateSystem(float timeDelta)
	{
	}

	void AudioManager::addAudioExtension(chstr extension)
	{
		this->extensions += extension;
	}

	hstr AudioManager::findAudioFile(chstr filename) const
	{
		if (hresource::exists(filename))
		{
			return hdbase::systemize(filename);
		}
		hstr result = _findFileWithExtensions(filename, this->extensions);
		if (result == "")
		{
			hstr newFilename = hfile::withoutExtension(filename);
			if (newFilename != filename)
			{
				result = _findFileWithExtensions(newFilename, this->extensions);
			}
		}
		return result;
	}

	Format AudioManager::_findFormat(chstr filename)
	{
		for (_SupportedFormat const& supportedFormat : supportedFormats)
		{
			if (filename.endsWith(supportedFormat.extension))
			{
				return supportedFormat.format;
			}
		}
		return Format::Unknown;
	}
	
}
