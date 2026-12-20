/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _DIRECTSOUND
#ifndef XAL_DIRECTSOUND_PLAYER_H
#define XAL_DIRECTSOUND_PLAYER_H

#include "xal/Player.h"

struct IDirectSoundBuffer;

namespace xal
{
	class Buffer;
	class Sound;

	class DirectSound_Player : public Player
	{
	public:
		DirectSound_Player(Sound* sound);
		~DirectSound_Player();

	protected:
		IDirectSoundBuffer* dsBuffer = nullptr;
		bool playing = false;
		int bufferCount = 0;
		int bufferQueued = 0;

		void _update(float timeDelta) override;

		bool _systemIsPlaying() const override;
		unsigned int _systemGetBufferPosition() const override;
		float _systemGetOffset() const override;
		void _systemSetOffset(float value) override;
		bool _systemPreparePlay() override;
		void _systemPrepareBuffer() override;
		void _systemReleaseData() override;
		void _systemUpdateGain() override;
		void _systemUpdatePitch() override;
		void _systemPlay() override;
		int _systemStop() override;
		int _systemUpdateStream() override;

		int _getProcessedBuffersCount() const;
		int _fillBuffers(int index, int count);
		void _copyBuffer(hstream& stream, int size, int count = 1);
		void _copySilence(int size, int count = 1);

	};

}
#endif
#endif
