#include <pebble.h>

static Window *s_window;
static TextLayer *s_line_layer;
static TextLayer *s_route_layer;
static Layer *s_dividers_layer;
static TextLayer *s_departures_layer;
static char s_departures[128];

static void show_departure_status(const char *status) {
  snprintf(s_departures, sizeof(s_departures), "%s", status);
  text_layer_set_text(s_departures_layer, s_departures);
}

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
    show_departure_status(departures_tuple->value->cstring);
    APP_LOG(APP_LOG_LEVEL_INFO, "Received departures: %s", s_departures);
    return;
  }

  Tuple *status_tuple = dict_find(iter, MESSAGE_KEY_status);
  if (status_tuple) {
    show_departure_status(status_tuple->value->cstring);
    APP_LOG(APP_LOG_LEVEL_INFO, "Received status: %s", s_departures);
  }
}

static void inbox_dropped_callback(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Message dropped: %d", (int)reason);
  show_departure_status("Message dropped");
}

static void outbox_failed_callback(DictionaryIterator *iter, AppMessageResult reason,
                                   void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Refresh request failed: %d", (int)reason);
  show_departure_status("Refresh failed");
}

static void select_click_handler(ClickRecognizerRef recognizer, void *context) {
  request_refresh();
}

static void click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click_handler);
}

static TextLayer *create_text_layer(GRect frame, GFont font, GTextAlignment alignment,
                                    GColor text_color, GColor background_color) {
  TextLayer *layer = text_layer_create(frame);
  text_layer_set_background_color(layer, background_color);
  text_layer_set_text_color(layer, text_color);
  text_layer_set_font(layer, font);
  text_layer_set_text_alignment(layer, alignment);
  return layer;
}

static void dividers_update_proc(Layer *layer, GContext *context) {
  GRect bounds = layer_get_bounds(layer);
  graphics_context_set_stroke_color(context, GColorCobaltBlue);
  graphics_draw_line(context, GPoint(0, 33), GPoint(bounds.size.w, 33));
  graphics_draw_line(context, GPoint(0, 61), GPoint(bounds.size.w, 61));
}

static void window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);

  s_line_layer = create_text_layer(
      GRect(0, -2, bounds.size.w, 61),
      fonts_get_system_font(FONT_KEY_LECO_42_NUMBERS), GTextAlignmentCenter,
      GColorWhite, GColorOxfordBlue);
  text_layer_set_text(s_line_layer, "1");
  layer_add_child(window_layer, text_layer_get_layer(s_line_layer));

  s_route_layer = create_text_layer(
      GRect(0, 59, bounds.size.w, 58),
      fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD), GTextAlignmentCenter,
      GColorWhite, GColorCobaltBlue);
  text_layer_set_text(s_route_layer, "Rökubbsgatan\n→ Stora Essingen");
  layer_add_child(window_layer, text_layer_get_layer(s_route_layer));

  s_dividers_layer = layer_create(GRect(14, 117, bounds.size.w - 28, 108));
  layer_set_update_proc(s_dividers_layer, dividers_update_proc);
  layer_add_child(window_layer, s_dividers_layer);

  s_departures_layer = create_text_layer(
      GRect(4, 117, bounds.size.w - 8, 111),
      fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD), GTextAlignmentCenter,
      GColorOxfordBlue, GColorClear);
  text_layer_set_text(s_departures_layer, "Loading...");
  text_layer_set_overflow_mode(s_departures_layer, GTextOverflowModeTrailingEllipsis);
  layer_add_child(window_layer, text_layer_get_layer(s_departures_layer));
}

static void window_unload(Window *window) {
  text_layer_destroy(s_departures_layer);
  layer_destroy(s_dividers_layer);
  text_layer_destroy(s_route_layer);
  text_layer_destroy(s_line_layer);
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
