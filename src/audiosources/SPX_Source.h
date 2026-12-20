/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _FORMAT_SPX
#ifndef XAL_SPX_SOURCE_H
#define XAL_SPX_SOURCE_H

#include <hltypes/hstring.h>

#include "Source.h"

namespace xal
{
	class SPX_Source : public Source
	{
	public:
		SPX_Source(chstr filename, SourceMode sourceMode, BufferMode bufferMode);
		~SPX_Source();

		bool load(hstream& output) override;

	};

}

#endif
#endif
