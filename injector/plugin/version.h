#pragma once

#include "dzversion.h"

#define PLUGIN_MAJOR	0
#define PLUGIN_MINOR	0
#define PLUGIN_REV		1
#define PLUGIN_BUILD	0

#define PLUGIN_VERSION	DZ_MAKE_VERSION( PLUGIN_MAJOR, PLUGIN_MINOR, PLUGIN_REV, PLUGIN_BUILD )

/** Script-visible API revision. Bump whenever the QtScript surface changes. */
#define TMBI_INJECTOR_API_REV	3
