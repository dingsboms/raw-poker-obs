#include "icon.h"

#include <obs-module.h>

const char *icon_dark(void *type_data) {
  UNUSED_PARAMETER(type_data);
  return obs_module_file("icons/dark.svg");
}

const char *icon_light(void *type_data) {
  UNUSED_PARAMETER(type_data);
  return obs_module_file("icons/light.svg");
}
