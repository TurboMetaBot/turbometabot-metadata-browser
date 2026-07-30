#pragma once

/**
	Build-time UI mode (set via CMake TCP_RELEASE_BUILD).

	Release (TCP_RELEASE_BUILD=1):
	  - No developer probe toolbar (Type Check).
	  - Console log + status line always visible at the bottom.

	Dev (TCP_RELEASE_BUILD=0):
	  - Probe toolbar hidden until setDeveloperMode(true) (probes / validation).
	  - Log visible in developer mode or while a scan is running.
*/

#ifndef TCP_RELEASE_BUILD
#define TCP_RELEASE_BUILD 0
#endif
