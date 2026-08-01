Pebble.addEventListener("ready", function() {
    // PebbleKit JS is ready!
    console.log("PebbleKit JS ready!");

    Pebble.sendAppMessage(
        {
            nextBus: 69,
        },
        () => console.log("message sent"),
        (e) => console.error("could not send message:", e)
    );
});
