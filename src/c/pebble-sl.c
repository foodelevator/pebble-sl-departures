#include <pebble.h>

static Window *s_window;
static Layer *s_animated_layer;
static Layer *s_navigation_layer;
static Layer *s_line_background_layer;
static Layer *s_route_background_layer;
static TextLayer *s_line_layer;
static TextLayer *s_route_layer;
static Layer *s_dividers_layer;
static TextLayer *s_departures_layer;
static char s_line[16];
static char s_route[128];
static char s_departures[128];
static char s_pending_line[16];
static char s_pending_route[128];
static char s_pending_departures[128];
static char s_departure_clock[3][6];
static time_t s_departure_time[3];
static uint8_t s_departure_count;
static AppTimer *s_countdown_timer;
static PropertyAnimation *s_slide_animation;
static int8_t s_navigation_direction;
static uint16_t s_route_index;
static uint16_t s_route_count;
static bool s_sliding_out;

static const uint32_t SCROLL_OUT_DURATION = 80;
static const uint32_t SCROLL_IN_DURATION = 110;
static const int16_t SCROLL_OUT_DISTANCE = 20;
static const int16_t SCROLL_IN_DISTANCE = 8;

static void update_departures_from_schedule(void);
static void countdown_timer_callback(void *context);

static void clear_departure_schedule(void) {
  s_departure_count = 0;
  if (s_countdown_timer) {
    app_timer_cancel(s_countdown_timer);
    s_countdown_timer = NULL;
  }
}

static long departure_minutes_at(time_t expected, time_t now,
                                 uint16_t milliseconds) {
  long seconds = (long)(expected - now);
  if (milliseconds > 0) {
    --seconds;
  }
  return seconds > 0 ? seconds / 60 : 0;
}

static void schedule_countdown_update(void) {
  if (s_departure_count == 0 || s_countdown_timer) {
    return;
  }

  time_t now;
  uint16_t milliseconds;
  time_ms(&now, &milliseconds);
  uint32_t next_delay_ms = 0;

  for (uint8_t i = 0; i < s_departure_count; ++i) {
    long minutes = departure_minutes_at(s_departure_time[i], now, milliseconds);
    if (minutes == 0) {
      continue;
    }

    // This is the first whole second whose rounded-down minute value is lower.
    time_t update_at = s_departure_time[i] - minutes * 60 + 1;
    long delay_ms = (long)(update_at - now) * 1000 - milliseconds;
    if (delay_ms < 1) {
      delay_ms = 1;
    }
    if (next_delay_ms == 0 || (uint32_t)delay_ms < next_delay_ms) {
      next_delay_ms = (uint32_t)delay_ms;
    }
  }

  if (next_delay_ms > 0) {
    s_countdown_timer = app_timer_register(
        next_delay_ms, countdown_timer_callback, NULL);
  }
}

static void update_departures_from_schedule(void) {
  time_t now;
  uint16_t milliseconds;
  time_ms(&now, &milliseconds);
  char departures[sizeof(s_departures)] = "";
  size_t used = 0;

  for (uint8_t i = 0; i < s_departure_count; ++i) {
    long minutes = departure_minutes_at(
        s_departure_time[i], now, milliseconds);
    int written = snprintf(departures + used, sizeof(departures) - used,
                           "%s%s (%ld min)", i ? "\n" : "",
                           s_departure_clock[i], minutes);
    if (written < 0 || (size_t)written >= sizeof(departures) - used) {
      break;
    }
    used += (size_t)written;
  }

  if (strcmp(s_departures, departures) != 0) {
    snprintf(s_departures, sizeof(s_departures), "%s", departures);
    text_layer_set_text(s_departures_layer, s_departures);
  }
}

static void countdown_timer_callback(void *context) {
  s_countdown_timer = NULL;
  if (s_departure_count > 0) {
    update_departures_from_schedule();
    schedule_countdown_update();
  }
}

static bool parse_timestamp(const char *value, const char **end,
                            time_t *timestamp) {
  uint32_t result = 0;
  const char *cursor = value;

  if (*cursor < '0' || *cursor > '9') {
    return false;
  }

  while (*cursor >= '0' && *cursor <= '9') {
    uint8_t digit = (uint8_t)(*cursor - '0');
    // time_t is a signed 32-bit value on Pebble.
    if (result > 214748364UL ||
        (result == 214748364UL && digit > 7)) {
      return false;
    }
    result = result * 10 + digit;
    ++cursor;
  }

  if (result == 0) {
    return false;
  }

  *end = cursor;
  *timestamp = (time_t)result;
  return true;
}

static void set_departure_schedule(const char *value) {
  clear_departure_schedule();
  const char *cursor = value;

  while (*cursor && s_departure_count < ARRAY_LENGTH(s_departure_time)) {
    const char *comma = strchr(cursor, ',');
    if (!comma || comma - cursor != 5) {
      break;
    }

    const char *end;
    time_t timestamp;
    if (!parse_timestamp(comma + 1, &end, &timestamp)) {
      break;
    }

    memcpy(s_departure_clock[s_departure_count], cursor, 5);
    s_departure_clock[s_departure_count][5] = '\0';
    s_departure_time[s_departure_count] = timestamp;
    ++s_departure_count;

    if (*end != '\n') {
      break;
    }
    cursor = end + 1;
  }

  schedule_countdown_update();
}

static void show_departure_status(const char *status) {
  snprintf(s_departures, sizeof(s_departures), "%s", status);
  text_layer_set_text(s_departures_layer, s_departures);
}

static void show_loading_state(void) {
  clear_departure_schedule();
  s_line[0] = '\0';
  s_route[0] = '\0';
  s_departures[0] = '\0';
  text_layer_set_text(s_line_layer, s_line);
  text_layer_set_text(s_route_layer, s_route);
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

static void apply_pending_content(void) {
  snprintf(s_line, sizeof(s_line), "%s", s_pending_line);
  snprintf(s_route, sizeof(s_route), "%s", s_pending_route);
  text_layer_set_text(s_line_layer, s_line);
  text_layer_set_text(s_route_layer, s_route);
  if (s_departure_count > 0) {
    update_departures_from_schedule();
  } else {
    snprintf(s_departures, sizeof(s_departures), "%s", s_pending_departures);
    text_layer_set_text(s_departures_layer, s_departures);
  }
}

static void slide_stopped_handler(Animation *animation, bool finished, void *context);

static void start_slide(GRect from, GRect to, uint32_t duration,
                        AnimationCurve curve) {
  s_slide_animation = property_animation_create_layer_frame(s_animated_layer, &from, &to);
  if (!s_slide_animation) {
    layer_set_frame(s_animated_layer, to);
    return;
  }

  Animation *animation = property_animation_get_animation(s_slide_animation);
  animation_set_duration(animation, duration);
  animation_set_curve(animation, curve);
  animation_set_handlers(animation, (AnimationHandlers) {
    .stopped = slide_stopped_handler,
  }, NULL);
  animation_schedule(animation);
}

static void slide_stopped_handler(Animation *animation, bool finished, void *context) {
  property_animation_destroy(s_slide_animation);
  s_slide_animation = NULL;

  if (!finished) {
    return;
  }

  GRect center = layer_get_bounds(window_get_root_layer(s_window));
  if (s_sliding_out) {
    apply_pending_content();
    GRect start = center;
    start.origin.y = s_navigation_direction * SCROLL_IN_DISTANCE;
    layer_set_frame(s_animated_layer, start);
    s_sliding_out = false;
    start_slide(start, center, SCROLL_IN_DURATION, AnimationCurveEaseOut);
  } else {
    layer_set_frame(s_animated_layer, center);
    s_navigation_direction = 0;
  }
}

static void animate_to_content(const char *line, const char *route, const char *departures) {
  snprintf(s_pending_line, sizeof(s_pending_line), "%s", line);
  snprintf(s_pending_route, sizeof(s_pending_route), "%s", route);
  snprintf(s_pending_departures, sizeof(s_pending_departures), "%s", departures);

  GRect from = layer_get_frame(s_animated_layer);
  GRect to = from;
  to.origin.y = -s_navigation_direction * SCROLL_OUT_DISTANCE;
  s_sliding_out = true;
  start_slide(from, to, SCROLL_OUT_DURATION, AnimationCurveLinear);
}

static void inbox_received_callback(DictionaryIterator *iter, void *context) {
  Tuple *line_tuple = dict_find(iter, MESSAGE_KEY_line);
  Tuple *route_tuple = dict_find(iter, MESSAGE_KEY_route);
  Tuple *departures_tuple = dict_find(iter, MESSAGE_KEY_departures);
  Tuple *departure_data_tuple = dict_find(iter, MESSAGE_KEY_departure_data);
  Tuple *status_tuple = dict_find(iter, MESSAGE_KEY_status);
  Tuple *route_index_tuple = dict_find(iter, MESSAGE_KEY_route_index);
  Tuple *route_count_tuple = dict_find(iter, MESSAGE_KEY_route_count);
  Tuple *body_tuple = departures_tuple ? departures_tuple : status_tuple;

  if (route_index_tuple) {
    int32_t index = route_index_tuple->value->int32;
    s_route_index = index > 0 ? index : 0;
  }
  if (route_count_tuple) {
    int32_t count = route_count_tuple->value->int32;
    s_route_count = count > 0 ? count : 0;
  }
  if (route_index_tuple || route_count_tuple) {
    layer_mark_dirty(s_navigation_layer);
  }

  if (departures_tuple && departure_data_tuple) {
    set_departure_schedule(departure_data_tuple->value->cstring);
  } else if (body_tuple) {
    clear_departure_schedule();
  }

  bool content_changed =
      (line_tuple && strcmp(s_line, line_tuple->value->cstring) != 0) ||
      (route_tuple && strcmp(s_route, route_tuple->value->cstring) != 0);
  if (content_changed && s_navigation_direction != 0 && !s_slide_animation) {
    animate_to_content(
        line_tuple ? line_tuple->value->cstring : s_line,
        route_tuple ? route_tuple->value->cstring : s_route,
        body_tuple ? body_tuple->value->cstring : s_departures);
    return;
  }

  if (line_tuple) {
    snprintf(s_line, sizeof(s_line), "%s", line_tuple->value->cstring);
    text_layer_set_text(s_line_layer, s_line);
  }

  if (route_tuple) {
    snprintf(s_route, sizeof(s_route), "%s", route_tuple->value->cstring);
    text_layer_set_text(s_route_layer, s_route);
    s_navigation_direction = 0;
  }

  if (departures_tuple && s_departure_count > 0) {
    update_departures_from_schedule();
  } else if (body_tuple) {
    show_departure_status(body_tuple->value->cstring);
  }

  if (body_tuple) {
    APP_LOG(APP_LOG_LEVEL_INFO, "Received departures/status: %s", s_departures);
  }
}

static void inbox_dropped_callback(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Message dropped: %d", (int)reason);
  clear_departure_schedule();
  show_departure_status("Message dropped");
}

static void outbox_failed_callback(DictionaryIterator *iter, AppMessageResult reason,
                                   void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Refresh request failed: %d", (int)reason);
  clear_departure_schedule();
  show_departure_status("Refresh failed");
}

static void up_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (!s_slide_animation) {
    s_navigation_direction = -1;
    send_command(MESSAGE_KEY_navigate, -1);
  }
}

static void select_click_handler(ClickRecognizerRef recognizer, void *context) {
  send_command(MESSAGE_KEY_refresh, 1);
}

static void down_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (!s_slide_animation) {
    s_navigation_direction = 1;
    send_command(MESSAGE_KEY_navigate, 1);
  }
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

static void line_background_update_proc(Layer *layer, GContext *context) {
  graphics_context_set_fill_color(context, GColorOxfordBlue);
  graphics_fill_rect(context, layer_get_bounds(layer), 0, GCornerNone);
}

static void route_background_update_proc(Layer *layer, GContext *context) {
  graphics_context_set_fill_color(context, GColorCobaltBlue);
  graphics_fill_rect(context, layer_get_bounds(layer), 0, GCornerNone);
}

static void dividers_update_proc(Layer *layer, GContext *context) {
  GRect bounds = layer_get_bounds(layer);
  graphics_context_set_stroke_color(context, GColorCobaltBlue);
  graphics_draw_line(context, GPoint(0, 33), GPoint(bounds.size.w, 33));
  graphics_draw_line(context, GPoint(0, 61), GPoint(bounds.size.w, 61));
}

static void navigation_update_proc(Layer *layer, GContext *context) {
  GRect bounds = layer_get_bounds(layer);
  int16_t center_x = bounds.size.w / 2;
  graphics_context_set_stroke_color(context, GColorCobaltBlue);

  if (s_route_count > 0 && s_route_index > 0) {
    for (int16_t i = 0; i <= 6; ++i) {
      graphics_draw_line(context,
          GPoint(center_x - i, 3 + i),
          GPoint(center_x + i, 3 + i));
    }
  }

  if (s_route_count > 0 && s_route_index + 1 < s_route_count) {
    for (int16_t i = 0; i <= 6; ++i) {
      int16_t half_width = 6 - i;
      int16_t y = bounds.size.h - 9 + i;
      graphics_draw_line(context,
          GPoint(center_x - half_width, y),
          GPoint(center_x + half_width, y));
    }
  }
}

static void window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);

  s_line_background_layer = layer_create(GRect(0, 0, bounds.size.w, 59));
  layer_set_update_proc(s_line_background_layer, line_background_update_proc);
  layer_add_child(window_layer, s_line_background_layer);

  s_route_background_layer = layer_create(GRect(0, 59, bounds.size.w, 58));
  layer_set_update_proc(s_route_background_layer, route_background_update_proc);
  layer_add_child(window_layer, s_route_background_layer);

  s_animated_layer = layer_create(bounds);
  layer_add_child(window_layer, s_animated_layer);

  s_line_layer = create_text_layer(
      GRect(0, 3, bounds.size.w, 56),
      fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD), GTextAlignmentCenter,
      GColorWhite, GColorClear);
  layer_add_child(s_animated_layer, text_layer_get_layer(s_line_layer));

  s_route_layer = create_text_layer(
      GRect(0, 59, bounds.size.w, 58),
      fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD), GTextAlignmentCenter,
      GColorWhite, GColorClear);
  layer_add_child(s_animated_layer, text_layer_get_layer(s_route_layer));

  s_dividers_layer = layer_create(GRect(14, 117, bounds.size.w - 28, 108));
  layer_set_update_proc(s_dividers_layer, dividers_update_proc);
  layer_add_child(s_animated_layer, s_dividers_layer);

  s_departures_layer = create_text_layer(
      GRect(4, 117, bounds.size.w - 8, 111),
      fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD), GTextAlignmentCenter,
      GColorOxfordBlue, GColorClear);
  text_layer_set_overflow_mode(s_departures_layer, GTextOverflowModeTrailingEllipsis);
  layer_add_child(s_animated_layer, text_layer_get_layer(s_departures_layer));

  s_navigation_layer = layer_create(bounds);
  layer_set_update_proc(s_navigation_layer, navigation_update_proc);
  layer_add_child(window_layer, s_navigation_layer);

  show_loading_state();
}

static void window_unload(Window *window) {
  if (s_slide_animation) {
    animation_unschedule(property_animation_get_animation(s_slide_animation));
  }
  layer_destroy(s_navigation_layer);
  text_layer_destroy(s_departures_layer);
  layer_destroy(s_dividers_layer);
  text_layer_destroy(s_route_layer);
  text_layer_destroy(s_line_layer);
  layer_destroy(s_animated_layer);
  layer_destroy(s_route_background_layer);
  layer_destroy(s_line_background_layer);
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
  clear_departure_schedule();
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
