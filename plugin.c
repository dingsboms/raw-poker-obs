#include <curl/curl.h>
#include <obs-module.h>

#include "card.h"
#include "pieces.h"
#include "shapes.h"
#include "table.h"

// Generates the small functions every plugin must have, e.g. its OBS version.
OBS_DECLARE_MODULE()

// OBS calls this once at startup. Returning false means "don't load me".
bool obs_module_load(void) {
  if (!shapes_load()) return false;
  curl_global_init(CURL_GLOBAL_DEFAULT); // the network library
  obs_register_source(&card_info);
  obs_register_source(&table_info);
  obs_register_source(&pot_piece_info);
  obs_register_source(&seat_piece_info);
  blog(LOG_INFO, "[raw-poker] loaded");
  return true;
}

// OBS calls this once when it quits.
void obs_module_unload(void) {
  shapes_unload();
  blog(LOG_INFO, "[raw-poker] goodbye");
}
