# SWL2001-Zephyr

LoRa Basics Modem port for Zephyr.

## Project development setup

To work on this repository directly, first install
[west](https://developer.nordicsemi.com/nRF_Connect_SDK/doc/latest/nrf/gs_installing.html#install-west)
and [east](https://github.com/IRNAS/irnas-east-software). Then initialize a workspace and install
the toolchain used by the project:

```shell
east init -m https://github.com/IRNAS/SWL2001-Zephyr SWL2001-Zephyr
cd SWL2001-Zephyr/project

# Set up east globally (this only needs to be done once on each machine)
east install nrfutil-toolchain-manager
# Install the toolchain for the NCS version used by this project
east install toolchain

# Run `west update` via east to fetch the workspace modules
east update
```

## Adding to your existing project as a module

1. Update your `west.yml`. First in the `remotes` section add:

   ```yaml
   - name: irnas
     url-base: https://github.com/irnas
   ```

2. Then in the `projects` section add at the bottom:

   ```yaml
   - name: SWL2001-Zephyr
     repo-path: SWL2001-Zephyr
     path: irnas/SWL2001-Zephyr
     remote: irnas
     revision: <release-tag | branch | commit hash>
   ```

3. Then run `west update` from your project directory. `West` will download the repository and add
   it to `../irnas/SWL2001-Zephyr/`.

## Configuration

Please see `drivers/Kconfig` for all configuration options.

For basic usage, the default options should be sufficient.

By default, all regions are enabled. If only some regions should be compiled in, set
`CONFIG_LORA_BASICS_MODEM_ENABLE_ALL_REGIONS=n` and enable only the regions needed.

The following additional features are disables by default and should be enabled only if required by
the application.

```Kconfig
LORA_BASICS_MODEM_D2D
LORA_BASICS_MODEM_FILE_UPLOAD
LORA_BASICS_MODEM_MULTICAST
LORA_BASICS_MODEM_PERSISTENT_JOIN_SESSION
LORA_BASICS_MODEM_RADIO_QUIESCE
LORA_BASICS_MODEM_STREAM
LORA_BASICS_MODEM_TIME_SYNC
LORA_BASICS_MODEM_USE_GNSS
```

Due to how Semtech has implemented the modem lib, you will get a runtime error when using a feature
that is not enabled (a compile-time error would be preferred, but alas).

Additional logging from the `smtc_app` module can be adjusted with the `CONFIG_SMTC_APP_LOG_LEVEL_*`
config. The `printers` are enabled by default if either `LOG` or `PRINTK` are enabled. If they are
not needed, set `CONFIG_LORA_BASICS_MODEM_PRINTERS=n`.

### Direct radio access with radio quiesce

`LORA_BASICS_MODEM_RADIO_QUIESCE` enables `smtc_modem_hal_quiesce_radio()` in
`smtc_modem_hal_init.h`. An application that drives the LR11xx directly between modem operations
calls it to stop LoRa Basics Modem (LBM) from using the radio. Without the option, the HAL is built
without the function, and a call to it fails to compile with a message that names the option.

The function needs `CONFIG_LR11XX_EVENT_TRIGGER_GLOBAL_THREAD=y`, the LR11xx driver default. With
another event trigger it returns `-ENOTSUP`.

A handover follows these steps. No other LBM call may run in parallel with them. The simplest way is
to make all LBM calls from the same thread.

1. Suspend the modem with `smtc_modem_suspend_before_user_radio_access()`.
2. Call `smtc_modem_hal_quiesce_radio()`. Do not call it from an ISR, from the system workqueue or
   from a callback that LBM calls, such as a modem event callback. It returns 0 on success,
   `-EWOULDBLOCK` when it is called from an ISR, from the system workqueue or before
   `smtc_modem_hal_init()`, `-ENOTSUP` with another event trigger and `-EIO` when a GPIO or LR11xx
   call fails.
3. Use the radio. Do not run the LBM engine and do not call other LBM functions in the meantime.
   Many of them enable the LR11xx event pin interrupt again.
4. Clear the LR11xx IRQ flags, for example by calling `smtc_modem_hal_quiesce_radio()` again. Then
   call `smtc_modem_hal_irq_reset_radio_irq()` and `smtc_modem_resume_after_user_radio_access()`.
   The other way back is to initialize the modem again with `smtc_modem_init()`. Until one of these
   calls, the HAL drops the timer and radio IRQ callbacks of LBM.

The HAL does not tell LBM about the callbacks that it drops, so an LBM radio task that is still
running when the radio is quiesced never ends. The suspend in step 1 takes the radio from LBM first.
If you skip step 1, hand the radio back with `smtc_modem_init()`, not with step 4.

The comment on `smtc_modem_hal_quiesce_radio()` in `smtc_modem_hal_init.h` describes the function in
full.

## SWL2001 Development instructions

This section describes how to update this repository when Semtech updates.

### How to update when Semtech updates

copy `smtc_modem_api`, `smtc_modem_core`, `smtc_modem_hal` from SWL2001 to the `smtc` folder. Go
over the makefiles from the `makefiles` folder and compare to `smtc/CMakeLists.txt` from this
repository.

Check the changelog in the `smtc_modem_core/radio_drivers/lr11xx_driver` folder for the version.
That exact version is required to be included via `west.yml`. None of the files from
`smtc_modem_core/radio_drivers` are actually included in the build. They are there since we copy all
files from Semtech's SWL2001 repository.

Check `smtc_modem_hal_impl/smtc_modem_hal.c` and implement any new hal functions (from
`smtc_modem_hal.h`).

Check `ral_lr11xx_bsp_impl/ral_lr11xx_bsf.c` and implement any new ral functions (from
`ral_lr11xx_bsp.h`)

### RAL implementation

Our implementation of `ral_lr11xx_bsf.c` is based on
`SWL2001/utilities/user_app/radio_hal/ral_lr11xx_bsp.c` but uses our `lr11xx` driver in the
implementation.

### smtc_app

The `apps_common` folder contains helpers and wrappers that ease sample and application development.
The code is based on `SWSD001/apps/common` and `SWSD001/lora_basics_modem/printers`.

If any further "common" functionality is discovered when using this lib in our projects, it should
be added to `apps_common/smtc_app`, so it becomes available for use in other projects.
