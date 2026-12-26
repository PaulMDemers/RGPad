# RGPad controls and diagnostics

Open **Apps & Games → Apps → RGPad**. In SimpleMenu, R2 refreshes the current section. Choose with the D-pad, press A to connect, or B to leave. Hold **Select + Start for 1.2 seconds** to exit an active mode. Wait for the menu before starting another USB application.

| Mode | Host | USB functions |
|---|---|---|
| Computer | Mac or another USB HID host | Standard HID gamepad plus Adam's existing ECM interface |
| Original Xbox | Original Xbox controller port via a direct data adapter | Single Duke XID interface, no Ethernet |

Starting or exiting either mode briefly disconnects USB. Finish transfers first. Leave Adam's USB setting at ECM. The helper temporarily pauses the charger hotplug rule so the cable can be moved between hosts. Connect the Xbox directly without a USB hub. After leaving Xbox mode, reconnect to the Mac to resume SSH. Computer mode uses generic HID. Games that require Windows XInput may need controller remapping.

## Controls

| Handheld | Computer | Original Xbox |
|---|---|---|
| A, B, X, Y | Buttons 1–4 | Same letter, full pressure |
| L1, R1 | Buttons 5–6 | White, Black |
| L2, R2 | Buttons 7–8 | Left and right triggers, on or off |
| Select, Start | Buttons 9–10 | Back, Start |
| L3, R3 | Buttons 11–12 | Stick clicks |
| D-pad | Buttons 13–16 | Up, Down, Left, Right |
| Sticks | X, Y, Rx, Ry | Signed 16-bit axes with Y inverted |

The OPK takes exclusive evdev grabs on the buttons and sticks. The handheld display shows input state. Xbox motor commands are accepted but do not drive vibration. The exit chord is also visible to the host.

## USB helper and recovery

See the [build and install instructions](../README.md) for prerequisites, installation and removal. To refresh just the launcher image, run `make pad-art` from source or `./scripts/adam-install.sh artwork` from a bundle.

The OPK runs as od. Adam mounts the data card with `nosuid` and its system image read-only. A one-shot script, `/usr/local/etc/init.d/S85rgpad-stage`, copies the root-owned binary from `/media/data/.rgpad-usb` to a dedicated 256 KiB RAM filesystem at `/run/rgpad-bin` and exits. It runs once at installation and once per boot. No daemon or polling loop runs while the app is closed. The original mount options and sudo rules remain intact.

When the user selects a mode, RGPad starts the staged helper (root:admin, mode 4750, restricted to the Adam od UID). It accepts only hid or xid. The USB worker registers FunctionFS descriptors before the helper releases the ECM binding. The helper blocks on a pipe owned by the UI. Closing the app or losing the UI closes that pipe, causing the helper to remove the temporary function and restore normal ECM handling. Neither the UI nor the input worker runs as root. If the helper itself is forcibly killed during a mode change, a reboot clears temporary mounts and gadget state.

For diagnostics, check `/run/rgpad/log`, `pidof rgpad-usb` and `/sys/kernel/config/usb_gadget/mtp/configs/c.1`. No helper PID is expected at the menu. Exit RGPad before using Adam’s USB mode chooser.

## Xbox protocol

Based on Paul Demers' [working native USB firmware](https://github.com/PaulMDemers/RP2040-OGXbox-Controller/tree/88cd7154c12dfaeae1cf77c26598f0726945f517/firmware/RP2040_OGXbox_Controller). The MIT license is bundled as LICENSE-XID. The controller presents 045e:0202, class 0x58, subclass 0x42, 32-byte interrupt endpoints, 20-byte gamepad packets and six-byte motor reports. It supports the 6-, 80- and 16-byte descriptor requests and both capability queries. The JZ4770 driver requires a high-speed capable gadget. Full-speed and high-speed descriptors are both supplied, and Linux assigns endpoint numbers.

## macOS input demo

Run `make demo` from the project root on the Mac, or open `dist/RGPadDemo.app` in Finder after building. The app uses AppKit and IOKit and includes its own copy of the logo. Building requires the macOS Command Line Tools. Run `make demo-test` for a simulated report, release and disconnect test.

Connect the handheld via USB2 and select **Computer** in RGPad. The demo listens for Adam’s HID gamepad (049f:505a, usage page 1, usage 5) and can be opened before plugging in. Pressed buttons fill in, tested buttons retain a colored outline, and the sticks show live signed coordinates. Click both sticks to test L3 and R3. Test Select and Start separately to avoid exiting RGPad. Press **R** on the Mac to clear the test count or **⌘Q** to quit. Disconnecting resets the count. Closing the demo leaves the handheld in its current mode.

## Persistent Xbox diagnostics

With the handheld connected in ECM mode, enable logging once with `scripts/adam-ssh.sh 'mkdir -m 700 "$HOME/.rgpad"'`. The private directory on Adam's internal data partition persists across reboots. To disable logging and keep the files, rename the directory while RGPad is closed.

In Original Xbox mode, RGPad writes `~/.rgpad/xid.log`, keeping the last session as `xid.log.prev`. Each log stops growing at approximately 2 MiB. The boot ID and monotonic timestamps distinguish a reboot from an app restart. Logs include FunctionFS events, transfer failures and five-second memory samples. The app requests a disk flush at each sample and on normal exit. A sudden reset can lose recent entries. This is an application log and cannot capture a kernel panic directly.

Memory values are in KiB. The ui, pad, tx and rx columns are resident sizes of the UI, control process and two endpoint workers. Shared pages can appear in multiple processes. The avail and slab fields come from /proc/meminfo. The aio field is the system-wide AIO count. The uV field records battery voltage in microvolts. A value of -1 means the metric could not be read. The in and out counters track completed transfers, and setup counts control requests received. Host-side checks are still needed to verify the input data itself.

With the Mac connected and RGPad in Original Xbox mode, release the controls and run:

```sh
make build/xid-test
./build/xid-test --stress 300
```

The test alternates capability and live input requests, checks neutral interrupt reports, and sends zero-strength motor commands. Use `--idle` for the shorter input check. A deliberate `--reset` between runs resets the Duke USB connection and can produce expected shutdown errors in the endpoint workers. This test does not duplicate the exact Xbox host or power supply.

Exit RGPad and reconnect via ECM. Save the log before launching Xbox mode again:

```sh
mkdir -p build
scripts/adam-ssh.sh 'cat "$HOME/.rgpad/xid.log"' > build/rgpad-xid.log
python3 scripts/xid-summary.py
```

For a human-operated test run `./build/xid-test --live 150` and use both sticks and buttons normally. Avoid holding Select and Start together. The host checks report headers, reserved bytes, digital pressure values and possible stick encodings, then summarizes button coverage and axis ranges. This mode accepts any valid input, including a physically unintended press. The separate idle test checks that controls stay neutral.
