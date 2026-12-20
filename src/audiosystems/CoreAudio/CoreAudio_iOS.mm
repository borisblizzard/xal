/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#if defined(_COREAUDIO) && defined(_IOS)

#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>

#include <hltypes/hlog.h>

#include "xal/xal.h"

#include "audiosystems/CoreAudio/CoreAudio_AudioManager.h"

// reference article for the interruption/restore approach (originally for OpenAL):
// http://benbritten.com/2009/02/02/restarting-openal-after-application-interruption-on-the-iphone/

static bool sessionActive = true;
bool coreAudioRestoreSessionFailed = false;
static int coreAudioRestoreAttempts = 0;

// Set a sensible session category as early as possible, before the AudioManager (and
// therefore xal::manager) exists. Ambient respects the mute switch and mixes with other
// audio; apps that need playback while muted or in the background should set
// AVAudioSessionCategoryPlayback (or SoloAmbient) from application code after XAL init.
@interface xalCoreAudioiOSAppDelegate : NSObject
@end

@implementation xalCoreAudioiOSAppDelegate

+ (void)load
{
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(didFinishLaunching:) name:UIApplicationDidFinishLaunchingNotification object:nil];
}

+ (void)didFinishLaunching:(NSNotification*)notification
{
	[[AVAudioSession sharedInstance] setCategory:AVAudioSessionCategoryAmbient error:nullptr];
}

@end

bool coreAudioTryActivateSession()
{
	NSError* error = nil;
	[[AVAudioSession sharedInstance] setActive:YES error:&error];
	if (error != nil)
	{
		coreAudioRestoreSessionFailed = true;
		coreAudioRestoreAttempts++;
		if (coreAudioRestoreAttempts % 20 == 0)
		{
			hlog::writef(xal::logTag, "Failed restoring iOS Audio Session after %d attempts. Will keep trying...", coreAudioRestoreAttempts);
		}
		return false;
	}
	return true;
}

static void coreAudioFinishRestore()
{
	if (coreAudioRestoreAttempts > 0)
	{
		hlog::writef(xal::logTag, "Succeeded restoring iOS Audio Session after %d attempts.", coreAudioRestoreAttempts);
	}
	sessionActive = true;
	coreAudioRestoreSessionFailed = false;
	coreAudioRestoreAttempts = 0;
}

// mutexed version - safe to call from a notification callback (audio mutex not held)
bool restoreCoreAudioSession()
{
	if (!coreAudioTryActivateSession())
	{
		return false;
	}
	((xal::CoreAudio_AudioManager*)xal::manager)->resumeCoreAudioSession();
	coreAudioFinishRestore();
	return true;
}

// unmutexed version - call from within the audio update loop (audio mutex already held)
bool _restoreCoreAudioSession()
{
	if (!coreAudioTryActivateSession())
	{
		return false;
	}
	((xal::CoreAudio_AudioManager*)xal::manager)->_resumeCoreAudioSession();
	coreAudioFinishRestore();
	return true;
}

void suspendCoreAudioSession()
{
	[[AVAudioSession sharedInstance] setActive:NO error:nullptr];
	sessionActive = false;
	((xal::CoreAudio_AudioManager*)xal::manager)->suspendCoreAudioSession();
}

bool hasCoreAudioSessionRestoreFailed()
{
	return coreAudioRestoreSessionFailed;
}

bool CoreAudio_iOS_isAudioSessionActive()
{
	return sessionActive;
}

@interface CoreAudioSessionDelegate : NSObject
{
}
@end

@implementation CoreAudioSessionDelegate

- (void)handleInterruption:(NSNotification*)notification
{
	NSDictionary* info = notification.userInfo;
	NSInteger type = [[info valueForKey:AVAudioSessionInterruptionTypeKey] integerValue];
	switch (type)
	{
	case AVAudioSessionInterruptionTypeBegan:
		hlog::write(xal::logTag, "iOS audio interruption began.");
		suspendCoreAudioSession();
		break;
	case AVAudioSessionInterruptionTypeEnded:
	{
		hlog::write(xal::logTag, "iOS audio interruption ended.");
		NSNumber* options = [info objectForKey:AVAudioSessionInterruptionOptionKey];
		if (options != nil && ([options unsignedIntegerValue] & AVAudioSessionInterruptionOptionShouldResume) != 0)
		{
			hlog::write(xal::logTag, "Trying to restore audio session now.");
			if (!restoreCoreAudioSession())
			{
				hlog::write(xal::logTag, "Error resuming audio session, will try again later.");
			}
		}
		else
		{
			hlog::write(xal::logTag, "iOS audio interruption ended, but iOS says playback shouldn't be resumed yet.");
		}
		break;
	}
	default:
		break;
	}
}

- (void)handleMediaServicesReset:(NSNotification*)notification
{
	// The media server was reset: every audio object, including the output unit, is now
	// invalid and must be recreated. Stop all playback, make a new output unit and
	// reactivate the session; the next update starts the output unit again. Audio
	// does not auto-resume in this (rare) case - the application should re-trigger sounds.
	hlog::write(xal::logTag, "iOS media services were reset, rebuilding Core Audio state.");
	((xal::CoreAudio_AudioManager*)xal::manager)->resetCoreAudioSession();
	coreAudioTryActivateSession();
}

@end

static CoreAudioSessionDelegate* _sessionDelegate = nil;

void CoreAudio_iOS_init()
{
	_sessionDelegate = [[CoreAudioSessionDelegate alloc] init];
	[AVAudioSession sharedInstance]; // do not remove, forces the shared session to be created
	coreAudioTryActivateSession();
}

void CoreAudio_iOS_registerObservers()
{
	[[NSNotificationCenter defaultCenter] addObserver:_sessionDelegate selector:@selector(handleInterruption:) name:AVAudioSessionInterruptionNotification object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:_sessionDelegate selector:@selector(handleMediaServicesReset:) name:AVAudioSessionMediaServicesWereResetNotification object:nil];
}

void CoreAudio_iOS_destroy()
{
	if (_sessionDelegate != nil)
	{
		[[NSNotificationCenter defaultCenter] removeObserver:_sessionDelegate];
		[_sessionDelegate release];
		_sessionDelegate = nil;
	}
}

#endif
