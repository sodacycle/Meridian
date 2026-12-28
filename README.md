# Meridian

**Copy the photos from your smart telescope, sort them, and turn them into one clear picture.**

Meridian is a free desktop app for astrophotography. It takes the photos off a Seestar, sorts them into the folders [Siril](https://siril.org/) expects, combines them, and shows what is worth photographing tonight. You do not need to be an expert: every page starts simple, and one **Advanced** switch shows everything else.

![Meridian's photo viewer showing the Andromeda Galaxy](resources/images/photo-viewer.webp)

[Download](#download) · [Documentation](https://github.com/sodacycle/Meridian/wiki) · [Screenshots](https://github.com/sodacycle/Meridian/wiki/Screenshots) · [What's new](https://github.com/sodacycle/Meridian/wiki/Release-Notes-1.3.0) · [Report a problem](https://github.com/sodacycle/Meridian/issues)

## New in 1.3.0

See how the brightness of a star changes: measure it with Photometry in the Seestar app, and Meridian shows its light curve. Sort your objects by date, number of photos, disk space, brightness and more. On Windows, Meridian can now update itself. [More](https://github.com/sodacycle/Meridian/wiki/Release-Notes-1.3.0)

## New in 1.2.2

Meridian is now available for Windows, with an installer. It is the first Windows version, so please tell us how it goes. [More](https://github.com/sodacycle/Meridian/wiki/Release-Notes-1.2.2)

## New in 1.2.1

Small fixes: buttons and guides fit when your system uses a wide font, and a damaged photo no longer closes Meridian. [More](https://github.com/sodacycle/Meridian/wiki/Release-Notes-1.2.1)

## New in 1.2.0

Photos look right as soon as they open, without touching a slider. **My Photos** shows your best combined picture of each object. An object's path across the sky tells you when it is fully dark and when the object rises and sets. Seestar photos are no longer mirrored. [More](https://github.com/sodacycle/Meridian/wiki/Release-Notes-1.2.0)

## New in 1.1.1

Meridian can keep itself up to date. When it opens, it looks for a new version and asks whether you want it. You choose whether to hear about all updates, only the big ones, or none. [More](https://github.com/sodacycle/Meridian/wiki/Release-Notes-1.1.1)

## New in 1.1.0

Meridian has been reworked from the ground up to be simple to use. The separate windows are gone: everything now lives in one redesigned window with a clear menu, plain words, and a guide on every page. Copying and sorting your photos comes first and takes one button. Nothing was taken away, because every in-depth tool is still there behind the **Advanced** switch. [See everything that changed](https://github.com/sodacycle/Meridian/wiki/Release-Notes-1.1.0).

## What it does

### Get your photos ready

Plug in the telescope, choose a folder and press one button. Every object gets its own folder with `lights`, `darks`, `flats` and `biases` inside, and the JPEGs are kept apart, or left out if you don't need them. Nothing on the telescope is changed, nothing is overwritten, and photos you already have are skipped.

![Copy and sort](resources/images/copy-and-sort.webp)

### See everything you have photographed

One card per object with your best picture of it, a calendar of your nights, and a photo viewer. Your objects appear within seconds, even with tens of thousands of photos. They can stay on an external hard drive over USB: [what to expect from your drive](https://github.com/sodacycle/Meridian/wiki/Installation#what-to-expect-from-your-drive).

![My Photos](resources/images/my-photos.webp)

### Turn many photos into one

- **Check** your photos: flip through them, or let Meridian find the weak ones.
- **Combine** them: photos are lined up on their stars, and mosaics are joined into one wide picture. Drizzle, calibration frames and comets are covered too.
- **Finish** the picture with one press, then save it as JPEG, PNG or TIFF.
- **Prefer Siril?** Open your photos in it, or let it do the combining from inside Meridian.

![1,594 photos combined, before and after Finish the picture](resources/images/before-after.webp)
*1,594 photos of the Andromeda Galaxy, combined by Meridian (left) and finished with one press (right).*

### Know what is up tonight

The best objects for your location month by month, or all of them, with the best time and direction to look, and the planets and comets too. Cards show your own finished pictures, or one from Wikipedia. Plan your nights with the weather and the Moon in one calendar.

![Best picks for tonight](resources/images/best-picks.webp)

### Made for everyone

Works anywhere in the world, in English, Spanish, French, German, Brazilian Portuguese, Italian, Japanese and Simplified Chinese. Every page has a guide that shows you what to do, step by step.

## Download

The current release is **1.3.0**, for Windows and Linux.

### Windows

For Windows 10 (version 1809 or newer) and Windows 11, 64-bit. Tested on Windows 11.

| Download | What it is |
|---|---|
| [Meridian-1.3.0-Windows-Setup.exe](https://github.com/sodacycle/Meridian/releases/download/1.3.0/Meridian-1.3.0-Windows-Setup.exe) | **The installer.** Adds Meridian to the Start menu |
| [Meridian-1.3.0-Windows.zip](https://github.com/sodacycle/Meridian/releases/download/1.3.0/Meridian-1.3.0-Windows.zip) | Without installing: unpack it and start `Meridian.exe` in the `bin` folder |

Not sure? Take the installer. Windows may warn that it does not know this program: [what to do](https://github.com/sodacycle/Meridian/wiki/Installation#windows).

### Linux

There are two files. They look and work the same:

| Download | Your Linux system | Your processor |
|---|---|---|
| [Meridian-x86_64.AppImage](https://github.com/sodacycle/Meridian/releases/download/1.3.0/Meridian-x86_64.AppImage) | **Almost any**, old or new: Ubuntu 20.04, Debian 10, Linux Mint 20, Fedora 29, SteamOS 3.9, and everything newer | Any 64-bit Intel or AMD, old or new |
| [Meridian-CachyOS-x86_64.AppImage](https://github.com/sodacycle/Meridian/releases/download/1.3.0/Meridian-CachyOS-x86_64.AppImage) | **CachyOS.** Should also work on Arch Linux, EndeavourOS, Garuda, Manjaro, openSUSE Tumbleweed, Fedora 45 and Ubuntu 26.10, all fully updated | From about 2013 or newer |

Not sure? Take the first one. It runs on new computers just as well.

No installation is needed. Make the file executable and start it:

```bash
chmod +x Meridian-x86_64.AppImage
./Meridian-x86_64.AppImage
```

After that, Meridian can [update itself](https://github.com/sodacycle/Meridian/wiki/Installation#updating-and-removing), and always asks first. On Windows this works if you used the installer. With the .zip, Meridian opens the download page.

[Which AppImage to use](https://github.com/sodacycle/Meridian/wiki/Installation#which-appimage-to-use) has the details. Meridian is also written for macOS, but it still needs testing and some fixes there, so there is no download for it yet. If you want to try it anyway, build it as shown below.

## Build

You need Qt 6.6 or newer, CMake 3.16 or newer and a C++17 compiler. The [Installation](https://github.com/sodacycle/Meridian/wiki/Installation) page lists the packages for each system.

```bash
git clone https://github.com/sodacycle/Meridian.git
cd Meridian
cmake --preset default
cmake --build build --parallel
./build/bin/Meridian
```

| To make | Run |
|---|---|
| The AppImage for almost any Linux system | `./build-universal-appimage.sh` |
| The CachyOS AppImage, when run on CachyOS | `./build-appimage.sh` |
| A Windows folder, ready to share | `.\build-windows.ps1` |

### Tests

```bash
cmake -S . -B build-tests -DMERIDIAN_BUILD_TESTS=ON
cmake --build build-tests --parallel
ctest --test-dir build-tests --output-on-failure
```

The tests use made-up star fields, so you do not need any photos of your own.

## Privacy

Your photos stay on your computer. Meridian goes online only for the weather, your location, comet orbits, descriptions and pictures from Wikipedia, and new versions on GitHub, and rounds your location first. It asks before the first use. What it looked up is kept on your computer, and you can clear it or turn that off in Settings. [Privacy and Data](https://github.com/sodacycle/Meridian/wiki/Privacy-and-Data) lists what is sent, and where your settings are kept.

## Contributing

Bug reports, ideas and corrections to the translations are welcome in the [issues](https://github.com/sodacycle/Meridian/issues). The [Architecture](https://github.com/sodacycle/Meridian/wiki/Architecture) page explains how the code is organised, and the [Roadmap](https://github.com/sodacycle/Meridian/wiki/Roadmap) lists what still needs trying.

## License

[MIT](LICENSE)

Some of the data that comes with Meridian has its own terms:

- **Objects**, `src/ngc-ic-messier-catalog.json`: [OpenNGC](https://github.com/mattiaverga/OpenNGC) by Mattia Verga, [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
- **Lights at night**, `src/night-lights.bin`: [Black Marble 2016](https://science.nasa.gov/earth/earth-observatory/earth-at-night/maps) by NASA Earth Observatory, repacked with the faintest values left out.
