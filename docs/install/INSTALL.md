# Installing CEC Dock on the RT-950 Pro (first install)

**Version 1.3 — December 2026** · For CEC RT-950 Manager 0.6.2. The screenshots were taken with Manager 0.6: version numbers in them can be older.

This build runs CEC Dock 1.9.

This guide walks you through the **first** installation of the CEC Dock firmware on a Radtel RT-950 Pro. One guide covers both situations:

* a radio that has only ever run the **factory (stock) firmware**, and
* a radio that has **ever run third-party firmware** (firmware made by someone other than the manufacturer).

![First install at a glance](img/flow.svg)

> **Important: have you ever run third-party firmware on this radio?**
> This applies even if the radio is back on stock firmware now. In that case you **must** clear the SPI flash with the **CEC SPI Tool** (**Step 3**) before installing CEC Dock. Do not skip it.
>
> **Stock radio:** if the radio has only ever run the factory firmware, the CEC SPI Tool steps (Steps 1 to 3) are **not required, but recommended**. The first firmware install already writes the patch and fonts anyway.

## Which path am I on?

| My radio… | What to do |
|---|---|
| has only ever run the factory firmware | We recommend following **Steps 1 to 5** in order as well (CEC SPI Tool, backup and SPI clear with **CEC basic install**). Steps 1 to 3 are **not required on a stock radio, but recommended**: the first firmware install already writes the patch and fonts anyway. If you skip them, go straight to **Step 4**. |
| has ever run third-party firmware | Follow **Steps 1 to 5** in order. **Step 3 (SPI clear) is mandatory.** Steps 1 and 2 prepare the clear and the backup that lets you return to your previous firmware. Do not skip Step 3. |

### Why the paths differ

Third-party firmware leaves its own data in the radio's storage memory (the SPI flash). If that data sits in the areas CEC Dock uses (fonts, packages and so on), Dock wrongly believes they are already installed and does not work properly. A VFO value stored by that firmware can also show up after installation as a strange transmit offset such as `SHIFT +288.2`.

The SPI clear in Step 3 erases only the **14 areas** that CEC Dock and Manager write (1908 KB). These are exactly the areas that other third-party firmware used before, and the factory firmware never uses them, so the clear is safe for the stock OS. It never touches the factory calibration, the factory fonts and voice, the update header, your channels, the radio's settings, APRS or the start-up picture. It also takes the repeater shift out of the VFOs (direction none, offset 0) and writes the standard fonts and the SSB patch.

On a stock radio these areas hold nothing from third-party firmware, so the SPI clear is not required there. We still recommend it, because it leaves those areas in a known, clean state before CEC Dock is installed, and a backup taken with the CEC SPI Tool lets you return to the stock firmware later. If you skip it, the first firmware install writes the patch and fonts anyway.

You can back up the radio first (Step 2), and you can always return to your previous firmware (see [Returning to your previous firmware](#returning-to-your-previous-firmware)).

---

## What you need

| What | Notes |
|---|---|
| RT-950 Pro radio | Charge the battery to **50 % or more**. The radio must not switch off during installation. |
| Programming cable | USB serial cable (CH340 / CP210x / FTDI chip), plugged into the radio's speaker/microphone jack. |
| A computer | Windows 10 / 11, macOS, Linux, or Raspberry Pi 4 / 5 (64-bit OS). |
| CEC RT-950 Manager | You install it in Step 0. Download the file for your computer from the [release page](https://github.com/phdlee/RT950-AppStore/releases). |
| `CECSpiTool.BTF` | The SPI-clear firmware (the CEC SPI Tool). It comes with the Manager: the file is in the Manager's `firmware` folder. |
| `CECRT950ProBase_Radio.zip` | The CEC firmware: Dock (the base program, like an operating system) + Basic Skin (the main screen that controls the radio) + CEC Radio. It comes with the Manager: the file is in the Manager's `firmware` folder. |
| *(Previously third-party, optional)* A copy of your channels | Save your channels with your old firmware's own software. If the channel format differs, they are easier to enter again later. |

Keys used in this guide: **PF1** and **PF2** are **the two lowest buttons on the left side of the radio**.

![Keys used in this guide](img/radio_keys.svg)

---

## Step 0 - Install Manager and connect the cable

1. Unpack the Manager you downloaded.
    * **Windows:** extract `CECManager-<version>-win-x64.zip` to a folder (for example `Documents\CECManager`) and run `CECManager.exe`. If SmartScreen shows a warning, click **More info → Run anyway**. Keep the `apps`, `firmware` and `voicepacks` folders next to the executable.
    * **macOS / Linux / Raspberry Pi:** follow the `INSTALL-<platform>.md` file that came with the download.
2. Connect the cable to a USB port on the computer and to the radio.
3. Check the port. On Windows it looks like `COM3` or `COM5`, on Linux `/dev/ttyUSB0`, on macOS `/dev/cu.usbserial-…`. If no port appears, install the cable's driver (CH340: wch.cn, CP210x: Silicon Labs).
4. **Previously third-party:** close any other program that may hold the same port, such as another firmware's programming software (CPS) or a web tool.

## Entering the Update screen (PF1 + PF2)

You use this in Step 1 and again in Step 4. It starts the radio's own installer (the bootloader), so any firmware can be written no matter what is on the radio now. **This also works on top of third-party firmware.**

![Entering the Update screen](img/update_mode.svg)

1. **Switch the radio off.**
2. Hold **PF1 and PF2** together (the two lowest buttons on the left side) and switch the radio on.
3. When the **Update** screen appears, release the keys.

> If the radio starts normally instead of showing the Update screen, switch it off, press the two keys **first**, and then switch it on.
>
> **Previously third-party:** if that still does not work, the other firmware may have replaced the bootloader as well. Restore the factory install mode as its author describes, then start this guide again from the beginning.

---

## Step 1 - Install the CEC SPI Tool (PF1 + PF2)

**Previously third-party: required.** **Stock radio: not required, but recommended** (Steps 1 to 3).

The CEC SPI Tool (`CECSpiTool.BTF`) is a small service firmware with no radio functions. It lets Manager back up the radio's storage memory (the SPI flash) and clear the space CEC Dock will use. **Don't worry: it does not touch the areas the stock firmware uses.**

1. Start **CEC RT-950 Manager**. **Do not click Connect** on this page.

    ![Manager start page: do not click Connect](img/step01_manager_start.png)

2. In the left menu, click **Firmware**.

    ![Firmware page](img/step02_firmware_page.png)

3. Click **Choose another .BTF file…**

    ![Choose another .BTF file](img/step03_choose_btf.png)

4. Select `CECSpiTool.BTF`. It now appears in the list, selected.

    ![CECSpiTool.BTF selected](img/step04_cecspitool_selected.png)

5. Now put the radio in the Update screen: with the radio off, hold **PF1 + PF2** and switch it on (see [above](#entering-the-update-screen-pf1--pf2)). The radio must show the **Update** screen.
6. In Manager, under **Connection**, select the port of the radio's cable (here `COM55`), tick **The radio is in the Update screen (flashing mode…)**, and click **Update the firmware**.

    ![Select the port, tick the checkbox, click Update the firmware](img/step05_port_flash_mode_update.png)

7. In the confirmation window, click **Update**. Keep the cable connected and the battery charged for the next minute, and do not switch the radio off.

    ![Confirmation window: click Update](img/step06_confirm_update_spitool.png)

8. When the CEC SPI Tool is in the radio, Manager recognizes it automatically and opens the **Backup & Restore** page. The status at the top left reads **Connected - CECRT950SpiTool 1.2**.

    ![Backup & Restore page, connected to the SPI Tool](img/step07_backup_restore_connected.png)

---

## Step 2 - Back up (strongly recommended)

**Previously third-party: strongly recommended.** **Stock radio: not required, but recommended.** You need this backup if you ever want to return to your previous firmware. Do it once.

On the **Back up the radio** card of the **Backup & Restore** page, choose one:

* **Quick backup** (recommended): saves the areas that the initializer in Step 3 will clear. These are exactly the areas that other third-party firmware used before (and that the stock OS does not use), so this keeps the data such firmware stored there: channels, settings, apps, user info, start-up picture, APRS, SW list, QSO log and calibration. Manager describes it as *Everything you changed*. About 2 min 30 s.
* **Complete 4 MB**: the whole chip, including the factory fonts and voice data. About 6 min 27 s.

Then click **Start backup**. Do not unplug the cable while it runs. The backup file is saved in your **Documents** folder.

![Choose Complete 4 MB and click Start backup](img/step08_complete_4mb_backup.png)

*Previously third-party: both options keep the data the third-party firmware left behind, so you can return to it later. **Complete 4 MB** saves the radio exactly as it is now.*

---

## Step 3 - SPI clear: CEC basic install

> **Previously third-party: this step is mandatory.** Run the SPI clear with the CEC SPI Tool before installing CEC Dock.
>
> **Stock radio: not required, but recommended.** The first firmware install already writes the patch and fonts anyway.

What it does (see the card **SPI tool: initialize the Dock areas**):

* It erases only the **14 areas (1908 KB)** that Dock and Manager write, which are exactly the areas other third-party firmware used before: apps and skins, standard fonts, vector map, SSB patch, disk0, Dock settings, user information, QSO log and SW list. Fonts, apps and files left by third-party firmware disappear here.
* **Never touched:** the factory calibration, fonts and voice, the update header, the channels, the radio's settings, APRS and the start-up picture.
* **CEC basic install (recommended):** erases, then writes the standard fonts and the SSB patch. **Erase only** leaves the areas empty: do not choose it unless you have a specific reason.
* In both cases the repeater shift is taken out of the radio's VFOs (direction none, offset 0).

Steps in Manager:

1. After the backup, on the **SPI tool: initialize the Dock areas** card, select **CEC basic install (recommended)** and click **Initialize**.

    ![Select CEC basic install and click Initialize](img/step09_cec_basic_install_initialize.png)

2. Manager asks whether you really want to continue. Type `INIT` and click **Initialize**.

    ![Type INIT and click Initialize](img/step10_type_init.png)

3. When it finishes, the card shows a message such as: *Done: 71 of 477 sectors erased (the others were blank already), VFO shift off, standard fonts and SSB patch written and verified.* The page looks the same as before, but the radio's SPI flash is now cleared.

    ![Initialize done](img/step11_initialize_done.png)

If **FAILED** appears instead, run the step once more.

**Alternative: on the radio.** The CEC SPI Tool screen on the radio offers the same function. Press **MENU**; **1 CEC basic install (default)** is already selected (marked with `>`). Leave it, then press **#** to start (**EXIT** cancels). Do not choose `2 Erase only`.

| Selection screen | Finished screen |
|---|---|
| ![SPI Tool selection screen](img/spitool_choose.png) | ![SPI Tool finished screen](img/spitool_done.png) |

Everything up to this point was preparation, so that you can go back to your previous firmware (stock or third-party) at any time. **Now comes the actual installation.**

---

## Step 4 - Install CEC Dock (PF1 + PF2)

This is the step every radio needs, whether it went through Steps 1 to 3 or not.

For the first installation, use `CECRT950ProBase_Radio.zip`. It contains Dock (the base program, like an operating system), the Basic Skin (the main screen that controls the radio) and CEC Radio. We recommend it to anyone new to the CEC firmware. The installed skin and radio can be deleted at any time.

1. **Switch the radio off**, then hold **PF1 + PF2** and switch it on again to enter the **Update** screen (see [above](#entering-the-update-screen-pf1--pf2)).
2. In Manager, open the **Firmware** page and click **Choose another .BTF file…**

    ![Firmware page: Choose another .BTF file](img/step12_choose_dock_firmware.png)

3. Select `CECRT950ProBase_Radio.zip`. Its description reads `CECRT950ProBase.BTF + basicskin.cpk + radio.cpk + SSB patch`.
4. Make sure **The radio is in the Update screen (flashing mode…)** is ticked, then click **Update the firmware**.

    ![CECRT950ProBase_Radio.zip selected](img/step13_select_base_radio_zip.png)

5. In the confirmation window, click **Update**.

    ![Confirmation window: click Update](img/step14_confirm_update_dock.png)

6. The firmware is written (about 1 minute). Keep the cable connected and do not switch the radio off.

    ![Updating the firmware: progress](img/step15_updating_progress.png)

7. The radio restarts as CEC Dock and Manager reconnects by itself. Manager then installs and updates what is missing (Basic Skin, CEC Radio, maps and so on). **The radio switches off and on several times during this. That is normal: it restarts every time an app is installed.** Wait until Manager's progress display is finished.

---

## Step 5 - Check the result

* The radio's main screen is the CEC Basic Skin screen.
* **CEC Radio** is in the menu.
* No transmit offset such as `SHIFT +288.2` is shown on the main screen (in VFO mode).
* Manager's **Apps** page lists Basic Skin and CEC Radio as installed.
* **Previously third-party: check your channels.** If the other firmware stored channels in a different format, names or frequencies may look wrong. Check them on Manager's **Channels** page and fix them, or enter the channels you saved earlier again.

![After a successful install: the CEC home screen on the RT-950 Pro](img/step16_install_complete.jpg)

*After a successful install: the CEC home screen on the RT-950 Pro.*

You are done. Later updates are made with the radio switched on as usual, from Manager's **Firmware** page using **Dock release** (the Update screen is not needed).

---

## If something goes wrong

| Symptom | What to do |
|---|---|
| The port is not in the list | Install the cable driver, try another USB port, make sure no other program is using the port (for example other firmware's CPS), and click **Refresh** in Manager. |
| `the radio did not enter the bootloader` | Check that the radio is on the **Update** screen, that **The radio is in the Update screen (flashing mode…)** is ticked, and that the cable is fully inserted. |
| Writing the firmware stopped halfway | Do not worry: the bootloader is never changed. Enter the Update screen again with PF1 + PF2 and repeat the same step. |
| SPI clear says **FAILED** | Run Step 3 once more. If it keeps failing, ask for help and include a photo of the screen. |
| **SHIFT** is shown after installation | In channel mode, that channel's own transmit frequency is different: check it in VFO mode or fix the channel. If it is also shown in VFO mode, Step 3 was skipped: start again from Step 1. |
| Broken font or odd-looking apps | Step 3 was skipped, or **Erase only** was chosen. Start again from Step 1 and choose **CEC basic install** in Step 3. |
| The main screen is empty | With Manager connected, open the **Apps** page. It offers to install what is missing: click **Install**. |

## Returning to your previous firmware

1. Enter the Update screen with PF1 + PF2 and install **CECSpiTool.BTF** from Manager's **Firmware** page (same as Step 1).
2. Go to **Backup & Restore → Restore a backup**, choose the backup file from Step 2 and click **Restore to the radio**.
3. Enter the Update screen with PF1 + PF2 again. On the **Firmware** page choose **Choose another .BTF file…** and install your previous firmware's .BTF file: the manufacturer's stock firmware, or your previous third-party firmware. (If that firmware only supports its own installation tool, use that tool.)

The factory calibration values (transmit power, squelch, battery) are never erased or overwritten in any step.
