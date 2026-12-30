#ifndef NAMING_H
#define NAMING_H

#include <obs-module.h>

// The names of our sources in OBS's list. A player's source is named after the
// player. Call these on the same thread as OBS's windows.

// Makes a new source with this name, or "Mia 2" if something is already "Mia".
obs_source_t *naming_create(const char *id, const char *name,
                            obs_data_t *settings);

// Renames a source that still has the name OBS suggested, like "Raw Poker" or
// "Raw Poker 2". A name that the streamer typed stays.
void naming_replace_default(obs_source_t *source, const char *name);

// Someone else sits here now. Does nothing if the streamer has picked a name of
// their own.
void naming_follow(obs_source_t *source, const char *name);

#endif
