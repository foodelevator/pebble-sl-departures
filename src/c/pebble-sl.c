#include <pebble.h>

static Window *s_window;
static TextLayer *s_title_layer;
static TextLayer *s_route_layer;
static TextLayer *s_departures_layer;
static TextLayer *s_status_layer;
static char s_departures[128];

static void request_refresh(void) {
  DictionaryIterator *iter;
  AppMessageResult result = app_message_outbox_begin(&iter);
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not begin refresh message: %d", (int)result);
    return;
  }

  dict_write_uint8(iter, MESSAGE_KEY_refresh, 1);
  result = app_message_outbox_send();
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not send refresh message: %d", (int)result);
  }
}

static void inbox_received_callback(DictionaryIterator *iter, void *context) {
  Tuple *departures_tuple = dict_find(iter, MESSAGE_KEY_departures);
  if (departures_tuple) {
    snprintf(s_departures, sizeof(s_departures), "%s", departures_tuple->value->cstring);
    text_layer_set_text(s_departures_layer, s_departures);
    text_layer_set_text(s_status_layer, "Select to refresh");
    APP_LOG(APP_LOG_LEVEL_INFO, "Received departures: %s", s_departures);
    return;
  }

  Tuple *status_tuple = dict_find(iter, MESSAGE_KEY_status);
  if (status_tuple) {
    snprintf(s_departures, sizeof(s_departures), "%s", status_tuple->value->cstring);
    text_layer_set_text(s_departures_layer, s_departures);
    text_layer_set_text(s_status_layer, "Select to retry");
    APP_LOG(APP_LOG_LEVEL_INFO, "Received status: %s", s_departures);
  }
}

static void inbox_dropped_callback(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Message dropped: %d", (int)reason);
  text_layer_set_text(s_status_layer, "Message dropped");
}

static void outbox_failed_callback(DictionaryIterator *iter, AppMessageResult reason,
                                   void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Refresh request failed: %d", (int)reason);
  text_layer_set_text(s_status_layer, "Refresh failed");
}

static void select_click_handler(ClickRecognizerRef recognizer, void *context) {
  text_layer_set_text(s_status_layer, "Refreshing...");
  request_refresh();
}

static void click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click_handler);
}

static TextLayer *create_text_layer(GRect frame, GFont font, GTextAlignment alignment) {
  TextLayer *layer = text_layer_create(frame);
  text_layer_set_background_color(layer, GColorClear);
  text_layer_set_text_color(layer, GColorBlack);
  text_layer_set_font(layer, font);
  text_layer_set_text_alignment(layer, alignment);
  return layer;
}

static void window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);

  s_title_layer = create_text_layer(
      GRect(0, 5, bounds.size.w, 34),
      fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD), GTextAlignmentCenter);
  text_layer_set_text(s_title_layer, "Line 1");
  layer_add_child(window_layer, text_layer_get_layer(s_title_layer));

  s_route_layer = create_text_layer(
      GRect(4, 37, bounds.size.w - 8, 43),
      fonts_get_system_font(FONT_KEY_GOTHIC_18), GTextAlignmentCenter);
  text_layer_set_text(s_route_layer, "Rökubbsgatan\nto Stora Essingen");
  layer_add_child(window_layer, text_layer_get_layer(s_route_layer));

  s_departures_layer = create_text_layer(
      GRect(4, 81, bounds.size.w - 8, bounds.size.h - 103),
      fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD), GTextAlignmentCenter);
  text_layer_set_text(s_departures_layer, "Loading...");
  text_layer_set_overflow_mode(s_departures_layer, GTextOverflowModeTrailingEllipsis);
  layer_add_child(window_layer, text_layer_get_layer(s_departures_layer));

  s_status_layer = create_text_layer(
      GRect(4, bounds.size.h - 22, bounds.size.w - 8, 20),
      fonts_get_system_font(FONT_KEY_GOTHIC_14), GTextAlignmentCenter);
  text_layer_set_text(s_status_layer, "Fetching departures");
  layer_add_child(window_layer, text_layer_get_layer(s_status_layer));
}

static void window_unload(Window *window) {
  text_layer_destroy(s_status_layer);
  text_layer_destroy(s_departures_layer);
  text_layer_destroy(s_route_layer);
  text_layer_destroy(s_title_layer);
}

static void init(void) {
  s_window = window_create();
  window_set_background_color(s_window, GColorWhite);
  window_set_click_config_provider(s_window, click_config_provider);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });

  app_message_register_inbox_received(inbox_received_callback);
  app_message_register_inbox_dropped(inbox_dropped_callback);
  app_message_register_outbox_failed(outbox_failed_callback);

  AppMessageResult result = app_message_open(256, 64);
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Could not open AppMessage: %d", (int)result);
  }

  window_stack_push(s_window, true);
}

static void deinit(void) {
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
