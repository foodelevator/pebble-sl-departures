# pebble-sl

A Pebble watchapp written in C using the Pebble SDK.

## Commands

```sh
pebble build                              # build for all targetPlatforms
pebble install --emulator emery           # install and run on the emery emulator
pebble logs                               # see logs for the application. must run while the log happens - run in background
pebble emu-button click <up|down|select>  # click (up+down) a button in the emulator
pebble screenshot                         # screenshot the emulator and print the output path
pebble install --phone Pixel-7-Pro.m      # install the app on a real watch. always run this after you are done with making changes and want to present them to the user
```

## Target platform

**emery** is the Pebble Time 2, which this project is build for, as specified in `package.json`.

## Project layout

```
src/c/           C source for the watchapp
src/pkjs/        PebbleKit JS (phone-side) source
worker_src/c/    Background worker source, if any
resources/       Images, fonts, and other bundled resources
package.json     Project metadata (UUID, platforms, resources, message keys)
wscript          Build rules — usually no need to edit
```

## Documentation

Full SDK docs, tutorials, and API reference: <https://developer.repebble.com>
