#include <pebble.h>

static Window *s_window;
static TextLayer *s_line_layer;
static TextLayer *s_route_layer;
static Layer *s_dividers_layer;
static TextLayer *s_departures_layer;
static char s_line[16];
static char s_route[128];
static char s_departures[128];

static void show_departure_status(const char *status) {
  snprintf(s_departures, sizeof(s_departures), "%s", status);
  text_layer_set_text(s_departures_layer, s_departures);
}

static void send_command(uint32_t key, int8_t value) {
  DictionaryIterator *iter;
  AppMessageResult result = app_message_outbox_begin(&iter);
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not begin command message: %d", (int)result);
    return;
  }

  dict_write_int8(iter, key, value);
  result = app_message_outbox_send();
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not send command message: %d", (int)result);
  }
}

static void inbox_received_callback(DictionaryIterator *iter, void *context) {
  Tuple *line_tuple = dict_find(iter, MESSAGE_KEY_line);
  if (line_tuple) {
    snprintf(s_line, sizeof(s_line), "%s", line_tuple->value->cstring);
    text_layer_set_text(s_line_layer, s_line);
  }

  Tuple *route_tuple = dict_find(iter, MESSAGE_KEY_route);
  if (route_tuple) {
    snprintf(s_route, sizeof(s_route), "%s", route_tuple->value->cstring);
    text_layer_set_text(s_route_layer, s_route);
  }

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

static void up_click_handler(ClickRecognizerRef recognizer, void *context) {
  send_command(MESSAGE_KEY_navigate, -1);
}

static void select_click_handler(ClickRecognizerRef recognizer, void *context) {
  send_command(MESSAGE_KEY_refresh, 1);
}

static void down_click_handler(ClickRecognizerRef recognizer, void *context) {
  send_command(MESSAGE_KEY_navigate, 1);
}

static void click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_UP, up_click_handler);
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click_handler);
  window_single_click_subscribe(BUTTON_ID_DOWN, down_click_handler);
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
      fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD), GTextAlignmentCenter,
      GColorWhite, GColorOxfordBlue);
  text_layer_set_text(s_line_layer, "");
  layer_add_child(window_layer, text_layer_get_layer(s_line_layer));

  s_route_layer = create_text_layer(
      GRect(0, 59, bounds.size.w, 58),
      fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD), GTextAlignmentCenter,
      GColorWhite, GColorCobaltBlue);
  text_layer_set_text(s_route_layer, "No routes configured");
  layer_add_child(window_layer, text_layer_get_layer(s_route_layer));

  s_dividers_layer = layer_create(GRect(14, 117, bounds.size.w - 28, 108));
  layer_set_update_proc(s_dividers_layer, dividers_update_proc);
  layer_add_child(window_layer, s_dividers_layer);

  s_departures_layer = create_text_layer(
      GRect(4, 117, bounds.size.w - 8, 111),
      fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD), GTextAlignmentCenter,
      GColorOxfordBlue, GColorClear);
  text_layer_set_text(s_departures_layer, "Add routes in\nthe phone app");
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

  AppMessageResult result = app_message_open(512, 64);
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
