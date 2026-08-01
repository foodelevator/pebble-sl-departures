#include <pebble.h>

static Window *s_window;
static TextLayer *s_text_layer;
static char s_message[32];

static void inbox_received_callback(DictionaryIterator *iter, void *context) {
    Tuple *next_bus_tuple = dict_find(iter, MESSAGE_KEY_nextBus);
    if (!next_bus_tuple) {
        APP_LOG(APP_LOG_LEVEL_WARNING, "Received message without nextBus");
        return;
    }

    int32_t next_bus = next_bus_tuple->value->int32;
    snprintf(s_message, sizeof(s_message), "nästa buss: %ld", (long)next_bus);
    text_layer_set_text(s_text_layer, s_message);
    APP_LOG(APP_LOG_LEVEL_INFO, "Received nextBus: %ld", (long)next_bus);
}

static void inbox_dropped_callback(AppMessageResult reason, void *context) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Message dropped. Reason: %d", (int)reason);
}

static void prv_select_click_handler(ClickRecognizerRef recognizer, void *context) {
    text_layer_set_text(s_text_layer, "mitten");
}

static void prv_up_click_handler(ClickRecognizerRef recognizer, void *context) {
    text_layer_set_text(s_text_layer, "upp");
}

static void prv_down_click_handler(ClickRecognizerRef recognizer, void *context) {
    text_layer_set_text(s_text_layer, "ner");
}

static void prv_click_config_provider(void *context) {
    window_single_click_subscribe(BUTTON_ID_SELECT, prv_select_click_handler);
    window_single_click_subscribe(BUTTON_ID_UP, prv_up_click_handler);
    window_single_click_subscribe(BUTTON_ID_DOWN, prv_down_click_handler);
}

static void prv_window_load(Window *window) {
    Layer *window_layer = window_get_root_layer(window);
    GRect bounds = layer_get_bounds(window_layer);

    s_text_layer = text_layer_create(GRect(0, 72, bounds.size.w, 20));
    text_layer_set_text(s_text_layer, "tryck på en knapp");
    text_layer_set_text_alignment(s_text_layer, GTextAlignmentCenter);
    layer_add_child(window_layer, text_layer_get_layer(s_text_layer));
}

static void prv_window_unload(Window *window) {
    text_layer_destroy(s_text_layer);
}

static void prv_init(void) {
    s_window = window_create();
    window_set_click_config_provider(s_window, prv_click_config_provider);
    window_set_window_handlers(s_window, (WindowHandlers) {
        .load = prv_window_load,
        .unload = prv_window_unload,
    });
    const bool animated = true;
    window_stack_push(s_window, animated);
    app_message_register_inbox_received(inbox_received_callback);
    app_message_register_inbox_dropped(inbox_dropped_callback);

    AppMessageResult result = app_message_open(APP_MESSAGE_INBOX_SIZE_MINIMUM, 0);
    if (result != APP_MSG_OK) {
        APP_LOG(APP_LOG_LEVEL_ERROR, "Could not open AppMessage. Reason: %d", (int)result);
    }
}

static void prv_deinit(void) {
    window_destroy(s_window);
}

int main(void) {
    prv_init();

    APP_LOG(APP_LOG_LEVEL_DEBUG, "Done initializing, pushed window: %p", s_window);

    app_event_loop();
    prv_deinit();
}
