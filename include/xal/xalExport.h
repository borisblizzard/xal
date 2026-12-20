/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifndef XAL_EXPORT_H
#define XAL_EXPORT_H

	/// @def xalExport
	/// @brief Macro for DLL exports/imports.
	/// @def xalFnExport
	/// @brief Macro for function DLL exports/imports.
	#ifndef __HL_DLL__
		#define xalExport
		#define xalFnExport
	#else
		#ifdef _WIN32
			#ifdef XAL_EXPORTS
				#define xalExport __declspec(dllexport)
				#define xalFnExport __declspec(dllexport)
			#else
				#define xalExport __declspec(dllimport)
				#define xalFnExport __declspec(dllimport)
			#endif
		#else
			#define xalExport __attribute__ ((visibility("default")))
			#define xalFnExport __attribute__ ((visibility("default")))
		#endif
	#endif

#endif

