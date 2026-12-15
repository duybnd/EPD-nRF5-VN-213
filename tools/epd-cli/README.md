# epd-cli

Control a tag from the command line over Bluetooth LE: show a picture, switch to calendar or clock, change display options. Useful from a script, a cron job or an AI agent.

The computer must be within Bluetooth range of the tag (a few metres), and nothing else may be connected to it (close the web page first).

```sh
# with uv (dependencies are installed on the fly)
uv run epd.py scan
# or: pip install bleak pillow, then python3 epd.py ...

epd.py scan                               # list tags in range
epd.py info -d 2CD5                       # firmware, panel, settings
epd.py send photo.jpg -d 2CD5             # crop, dither and show a picture
epd.py send photo.jpg --size 128x250 --preview out.png   # only write a preview, nothing is sent
epd.py mode calendar -d 2CD5              # set the time and go back to the calendar
epd.py mode clock
epd.py mode random                        # dice, a card and six numbers, new every hour (new firmware)
epd.py set --lang vi --lunar on --week-start mon --flip off
epd.py clear
```

`-d` takes the name, its last four characters or the address; without it the first tag found is used.

`send` options: `--fit cover|contain|stretch`, `--rotate 0|90|180|270` (default 90 on a portrait panel; use 270 if the picture is upside down), `--contrast 1.3`, `--no-dither`, `--colors bw|bwr`, `--size WxH` (needed with firmware that does not report its panel).

Cron example, a new picture every morning at 7:

```
0 7 * * * cd /path/to/tools/epd-cli && uv run epd.py send /path/to/today.png -d 2CD5
```

On macOS the terminal needs the Bluetooth permission (System Settings → Privacy & Security → Bluetooth); cron jobs often do not get it, so a Raspberry Pi or another Linux machine is a better host. Every picture is a full refresh of the screen, so send one per hour at most to spare the battery.
