#ifndef ICON_H
#define ICON_H

// The spade next to our sources in OBS: a white one for dark themes and a dark
// one for light themes. They return the path to the picture, and OBS frees it.
const char *icon_dark(void *type_data);
const char *icon_light(void *type_data);

#endif
