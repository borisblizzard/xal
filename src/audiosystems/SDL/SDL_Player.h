/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _SDL
#ifndef XAL_SDL_PLAYER_H
#define XAL_SDL_PLAYER_H

#include "xal/Player.h"

#include "Utility.h"

namespace xal
{
	class Buffer;
	class Sound;

	class SDL_Player : public Player
	{
	public:
		SDL_Player(Sound* sound);

		bool mixAudio(hstream& stream, int size, bool first);

	protected:
		bool playing = false;
		int position = 0;
		float currentGain = 1.0f;
		unsigned char circleBuffer[STREAM_BUFFER];
		int readPosition = 0;
		int writePosition = 0;

		void _update(float timeDelta) override;

		inline bool _systemIsPlaying() const override { return this->playing; }
		unsigned int _systemGetBufferPosition() const override;
		float _systemGetOffset() const override;
		void _systemSetOffset(float value) override;
		bool _systemPreparePlay() override;
		void _systemPrepareBuffer() override;
		void _systemUpdateGain() override;
		void _systemPlay() override;
		int _systemStop() override;
		int _systemUpdateStream() override;

		int _fillBuffer(int size);
		void _getData(int size, unsigned char** data1, int* size1, unsigned char** data2, int* size2);

	};

}
#endif
#endif
