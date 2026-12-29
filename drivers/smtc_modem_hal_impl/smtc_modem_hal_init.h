/** @file smtc_modem_hal_init.h
 *
 * @brief Initializer of the smtc modem hal implementation
 *
 * @par
 * COPYRIGHT NOTICE: (c) 2022 Irnas.  All rights reserved.
 */

#ifndef SMTC_MODEM_HAL_INIT_H
#define SMTC_MODEM_HAL_INIT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <zephyr/device.h>

struct smtc_modem_hal_cb {
	/**
	 * @brief Get battery level callback
	 *
	 * @param [out] value The battery level (in permille (‰) , where 1000 ‰ means full battery).
	 * The application should set this to the most recent battery level it has available
	 *
	 * @return int 0 if the battery level was set, or a negative error code if no valid battery
	 * level is available
	 */
	int (*get_battery_level)(uint32_t *value);

	/**
	 * @brief Get temperature callback
	 *
	 * @param [out] value The temperature (in deg C). The application should set this to
	 * the most recent temperature value it has available
	 *
	 * @return int 0 if the temperature was set, or a negative error code if no valid
	 * temperature is available
	 */
	int (*get_temperature)(int32_t *value);

	/**
	 * @brief Get voltage level callback
	 *
	 * @param [out] value The voltage level (in mV). The application should set this to
	 * the most recent voltage level it has available
	 *
	 * @return int 0 if the voltage level was set, or a negative error code if no valid voltage
	 * level is available
	 */
	int (*get_voltage)(uint32_t *value);

#ifdef CONFIG_LORA_BASICS_MODEM_USER_STORAGE_IMPL

	/**
	 * @brief Persistently store context from the lora basics modem
	 *
	 * The application should use some persistent storage to store the context.
	 *
	 * @param[in] ctx_id The ID of the context to store. Each ID must be stored separately.
	 * @param[in] buffer The buffer to store.
	 * @param[in] size The size of the buffer to store, in bytes.
	 */
	void (*context_store)(const uint8_t ctx_id, const uint8_t *buffer, const uint32_t size);

	/**
	 * @brief Restore context to the lora basics modem
	 *
	 * The application should load the context from the persistent storage used in
	 * context_store.
	 *
	 * @param[in] ctx_id The ID of the context to restore.
	 * @param[in] buffer The buffer to read into.
	 * @param[in] size The size of the buffer, in bytes.
	 */
	void (*context_restore)(const uint8_t ctx_id, uint8_t *buffer, const uint32_t size);

#endif /* CONFIG_LORA_BASICS_MODEM_USER_STORAGE_IMPL */
};

/**
 * @brief Initialization of the hal implementation.
 *
 * This must be called before smtc_modem_init
 *
 * @param[in] lr11xx The device pointer of the lr11xx instance that will be used.
 * @param[in] hal_cb The callbacks to use for the hal implementation. Mus not be NULL. All of the
 * callbacks must be set.
 */
void smtc_modem_hal_init(const struct device *lr11xx, struct smtc_modem_hal_cb *hal_cb);

/**
 * @brief Re-initialization of the hal radio irq radio callbacks.
 *
 * This function must be called if after calling smtc_modem_suspend_before_user_radio_access()
 * function to directly access radio, user registers alternative radio irq functions with
 * lr11xx_board_attach_interrupt(). To resume usage of defout irq callbacks: prv_lr11xx_event_cb(),
 * this function must be called, before resuming usage of smtc modem by calling
 * smtc_modem_resume_after_user_radio_access(), otherwise event handling will not work.
 *
 * With CONFIG_LORA_BASICS_MODEM_RADIO_QUIESCE=y, this function also ends a quiesce started by
 * smtc_modem_hal_quiesce_radio().
 *
 */
void smtc_modem_hal_irq_reset_radio_irq(void);

#ifdef CONFIG_LORA_BASICS_MODEM_RADIO_QUIESCE

/**
 * @brief Stop the modem callbacks and put the LR11xx in standby for direct radio access.
 *
 * Call this function before application code drives the LR11xx directly between operations of
 * LoRa Basics Modem (LBM). It blocks the timer and radio IRQ callbacks of LBM in the HAL, cancels
 * such callbacks that are queued on the system workqueue and waits for one that is running. It
 * then detaches the radio IRQ callback, disables the LR11xx event pin interrupt, puts the LR11xx in
 * STDBY_RC and clears all LR11xx IRQ flags. It also drops a pending skip of the next radio IRQ,
 * which the LBM radio planner requests when it aborts a radio task.
 *
 * Before the call, suspend the modem with smtc_modem_suspend_before_user_radio_access(). The HAL
 * does not tell LBM about the callbacks that it drops, so an LBM radio task that is still running
 * when the radio is quiesced never ends. Without the suspend, hand the radio back only with
 * smtc_modem_init().
 *
 * While the radio is quiesced, do not run the LBM engine and do not call other LBM functions. Many
 * of them end in smtc_modem_hal_enable_modem_irq(), which enables the LR11xx event pin interrupt
 * again. Make sure that no LBM function runs in parallel with this function, for example by calling
 * this function, smtc_modem_hal_irq_reset_radio_irq() and all LBM functions from the same thread.
 * Do not drive the LR11xx or add or remove GPIO callbacks on the GPIO port of its event pin in
 * parallel with this function either. Until it returns, the function keeps its own GPIO callback in
 * place of the one of the LR11xx driver.
 *
 * The HAL drops the timer and radio IRQ callbacks of LBM until
 * smtc_modem_hal_irq_reset_radio_irq() or smtc_modem_init() runs. To hand the radio back, clear
 * the LR11xx IRQ flags, for example by calling this function again, then call
 * smtc_modem_hal_irq_reset_radio_irq() and smtc_modem_resume_after_user_radio_access(). The other
 * way back is to initialize the modem again with smtc_modem_init().
 *
 * Call it from a thread. Do not call it from an ISR, from the system workqueue or from a callback
 * that LBM calls, such as an event callback during smtc_modem_run_engine(). The call blocks while
 * an LBM callback runs on the system workqueue.
 *
 * The function works only with CONFIG_LR11XX_EVENT_TRIGGER_GLOBAL_THREAD=y, the LR11xx driver
 * default. It exists only with CONFIG_LORA_BASICS_MODEM_RADIO_QUIESCE=y.
 *
 * @retval 0 The LBM callbacks are blocked and drained, and the LR11xx is in standby with its IRQ
 *         flags cleared.
 * @retval -EWOULDBLOCK Called from an ISR or from the system workqueue, or called before
 *         smtc_modem_hal_init(). Nothing was changed.
 * @retval -ENOTSUP The LR11xx event trigger is not CONFIG_LR11XX_EVENT_TRIGGER_GLOBAL_THREAD.
 *         Nothing was changed.
 * @retval -EIO A GPIO or LR11xx call failed, so the LR11xx may not be in standby. The LBM
 *         callbacks stay blocked until smtc_modem_hal_irq_reset_radio_irq() or smtc_modem_init()
 *         runs. If the GPIO callback of the LR11xx driver was not registered, this function does
 *         not add it back, and the owner that removed it must restore it first.
 */
int smtc_modem_hal_quiesce_radio(void);

#else

/* Without the option the HAL has no such function. A call stops the build with this message.
 * The __error__ spelling cannot collide with an application macro named error. */
int smtc_modem_hal_quiesce_radio(void) __attribute__((
	__error__("enable CONFIG_LORA_BASICS_MODEM_RADIO_QUIESCE to use this function")));

#endif /* CONFIG_LORA_BASICS_MODEM_RADIO_QUIESCE */

#ifdef __cplusplus
}
#endif

#endif /* SMTC_MODEM_HAL_INIT_H */
