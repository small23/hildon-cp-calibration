# Screen calibration for Maemo Leste

Adds **Screen calibration** to the Hildon control panel: shows five targets,
works out the correction from where you actually touched, and applies it to the
touchscreen through XInput.

## Why it exists

Maemo Leste ships one calibration matrix for every device, baked into a udev
rule (`leste-config-n900`). Individual units differ, and there was no way for a
user to calibrate their own screen — the Fremantle applet was a closed Nokia
binary and never made it to Leste. The wish has been on the community list for
years.

## How it stores the result

The system rule is left alone: editing it needs root and would be lost on the
next package update. Instead the applet writes your matrix to
`~/.config/screen-calibration`, and `/etc/X11/Xsession.d/60screen-calibration`
reapplies it when you log in. If you never calibrate, nothing changes.

## Notes

While measuring, the calibration matrix is reset to identity — otherwise the
applet would be calibrating against its own correction. Touches will land in
the wrong place during those five taps; that offset is exactly what is being
measured. Any key cancels and restores the previous matrix, and a watchdog does
the same after 75 seconds if something goes wrong.

## Building

```sh
make
sudo make install
```

Build-depends: `libgtk2.0-dev libhildon1-dev libosso-dev hildon-control-panel-dev
libxi-dev libx11-dev gettext`.

## How this was written

This code is AI-generated: it was written by Claude Opus 5 (Anthropic) working
with the repository owner. Every change was built for armhf and tried on a
Nokia N900 running Maemo Leste before it was committed.

## License

MIT. See [LICENSE](LICENSE).
