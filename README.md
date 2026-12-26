# RGPad

Turn an Anbernic RG350M running **Adam Image 2.1** into a wired USB controller for a computer or an original Xbox. Choose the mode on the handheld and see live feedback from both sticks and all 16 buttons.

<p align="center"><img src="artwork/rgpad.png" width="480" alt="RGPad launcher artwork showing an RG350M with a USB cable"></p>

| Mode | Connection | What the host sees |
| --- | --- | --- |
| Computer | USB data cable to a computer | Generic HID gamepad plus Adam's ECM Ethernet interface for SSH |
| Original Xbox | Direct USB-to-original-Xbox controller port adapter, without a hub | Duke-compatible XID controller. SSH is offline until you exit. |

Tested on the RG350M with Adam Image 2.1, a Mac, and an original Xbox. Computer mode uses HID. Games that require XInput may need a remapper. Xbox rumble commands are accepted, but the handheld does not vibrate.

## Prepare the handheld

1. Start [Adam Image](https://github.com/eduardofilo/RG350_adam_image) and open **USB Mode**. Choose **Ethernet → ECM**. Adam defaults to RNDIS.
2. Connect the right-hand **USB2 / charging port** to the Mac with a data cable. A USB-A to USB-C cable worked in testing.
3. Leave RGPad closed during installation. The installer connects as `od` at `10.1.1.2` and checks that the route uses the Anbernic USB network interface. See [Adam's system access guide](https://github.com/eduardofilo/RG350_adam_image/wiki/En:-4.-System-access) for account details.

The original factory firmware lacks the FunctionFS support used by RGPad. These instructions assume Adam is already installed. The installer uses the internal card and leaves the external ROM card alone.

## Install from a bundle

Download [`rgpad-adam.zip` from the latest release](https://github.com/PaulMDemers/RGPad/releases/latest/download/rgpad-adam.zip). Extract it on the Mac and run the installer from the extracted directory. No compiler is needed.

```sh
unzip rgpad-adam.zip -d rgpad-adam
cd rgpad-adam
./scripts/adam-install.sh install
```

Enter the Adam account password when prompted. SSH may ask more than once. The installer uses sudo to install the USB helper. **Copying only the OPK skips the helper required for mode switching.**

## Build and install from source

The build was tested on Apple Silicon macOS. Install the Xcode Command Line Tools (`xcode-select --install`), [Homebrew](https://brew.sh/), and Python 3. From a terminal:

```sh
git clone https://github.com/PaulMDemers/RGPad.git
cd RGPad
./scripts/setup.sh
make
make test
```

Setup uses Homebrew for LLVM, LLD and SquashFS. It downloads the pinned [RG350 Buildroot SDK](https://github.com/glebm/od-buildroot/releases/tag/2020-04-05-rg350-alpha), checks its SHA-256 digest and extracts the MIPS headers and libraries into `.tools/`. The default build produces `dist/rgpad.opk`, `dist/rgpad-usb` and `dist/rgpad.png`.

With the handheld connected in ECM mode, run:

```sh
make adam-usb
make pad-install
```

Use `make pad-bundle` to test and package the installer as `dist/rgpad-adam.zip`. To rebuild after changing the SDK, run `make clean` followed by `make test`.

## Play

Open **Apps & Games → Apps → RGPad** in SimpleMenu. Press **R2** to refresh the list if necessary. Select a mode with the D-pad, press **A** to connect or **B** to cancel.

- **Computer** — Leave the data cable connected. Run `make demo` from a source checkout on the Mac to open the live controller tester.
- **Original Xbox** — Connect the handheld directly to a controller port using the adapter. Avoid USB hubs. The triggers and face buttons report full pressure when pressed.

**Hold Select + Start for 1.2 seconds to exit** and restore normal ECM operation. Finish file transfers before changing modes because USB disconnects briefly. If SSH does not return, wait for SimpleMenu and reconnect the cable.

## What gets installed

| Internal card path | Purpose |
| --- | --- |
| `/media/data/apps/rgpad.opk` | UI and input worker, running as the regular Adam user |
| `/media/data/apps/.previews/rgpad.png` | SimpleMenu artwork |
| `/media/data/.rgpad-usb/rgpad-usb` | Root-owned helper for the two supported USB modes |
| `/usr/local/etc/init.d/S85rgpad-stage` | Copies the helper to RAM at boot and exits |

The script stages a setuid helper restricted to the Adam user. It starts only when you choose a mode and restores USB when the app closes. No RGPad service polls in the background. The installer leaves the kernel, root filesystem and sudo rules unchanged.

To update, exit RGPad and repeat the installation. To uninstall, run `make pad-remove` from the source tree or `./scripts/adam-install.sh remove` from the extracted bundle. Optional diagnostic logs under `~/.rgpad/` are retained.

## Development

- `make test` checks the MIPS binaries, OPK contents, controller mappings, artwork installation and Mac demo without a handheld.
- `make preview` runs the handheld UI on macOS. Install `brew install sdl2-compat sdl2_ttf` first. Use the arrow keys, Return and Escape. Hold Space to exit an active mode.
- `make pad-monitor` reads Computer mode reports on macOS for 15 seconds.
- `make xid-test` checks Original Xbox mode with the Mac acting as host. Install `brew install libusb` first and disconnect other Duke controllers.

See the [controller mappings and diagnostics](docs/rgpad.md) for USB recovery, logging and stress tests.

## License

RGPad is released under the [MIT License](LICENSE).

Xbox support adapts [Paul Demers' RP2040 controller firmware](https://github.com/PaulMDemers/RP2040-OGXbox-Controller). Its [MIT notice](packaging/LICENSE-XID) is included in the OPK and bundle.
