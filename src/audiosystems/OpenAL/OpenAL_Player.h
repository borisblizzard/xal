/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _OPENAL
#ifndef XAL_OPENAL_PLAYER_H
#define XAL_OPENAL_PLAYER_H

#include "xal/Player.h"

#include "Utility.h"

namespace xal
{
	class Buffer;
	class Sound;
	class OpenAL_AudioManager;

	class OpenAL_Player : public Player
	{
	public:
		friend class OpenAL_AudioManager;
		
		OpenAL_Player(Sound* sound);
		~OpenAL_Player();

		inline unsigned int getSourceId() const { return this->sourceId; }
		inline void setSourceId(unsigned int value) { this->sourceId = value; }
		
		void createOpenALBuffers();
		void destroyOpenALBuffers();

	protected:
		unsigned int sourceId = 0;
		unsigned int bufferIds[STREAM_BUFFER_COUNT];

		void _update(float timeDelta) override;

		bool _systemIsPlaying() const override;
		unsigned int _systemGetBufferPosition() const override;
		float _systemGetOffset() const override;
		void _systemSetOffset(float value) override;
		bool _systemPreparePlay() override;
		void _systemPrepareBuffer() override;
		void _systemUpdateGain() override;
		void _systemUpdatePitch() override;
		void _systemPlay() override;
		int _systemStop() override;
		int _systemUpdateStream() override;

		int _getQueuedBuffersCount() const;
		int _getProcessedBuffersCount() const;
		int _fillBuffers(int index, int count);
		void _queueBuffers(int index, int count);
		void _queueBuffers();
		void _unqueueBuffers(int index, int count);
		void _unqueueBuffers();
#ifdef _MAC
		float macSampleOffset = -1.0f;
#endif
		bool pendingPitchUpdate = false;

	};

}
#endif
#endif
