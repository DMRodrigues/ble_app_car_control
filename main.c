/* Copyright (c) 2014 Nordic Semiconductor. All Rights Reserved.
 *
 * The information contained herein is property of Nordic Semiconductor ASA.
 * Terms and conditions of usage are described in detail in NORDIC
 * SEMICONDUCTOR STANDARD SOFTWARE LICENSE AGREEMENT.
 *
 * Licensees are granted free, non-transferable use of the information. NO
 * WARRANTY of ANY KIND is provided. This heading must NOT be removed from
 * the file.
 *
 */

#include <stdint.h>
#include <string.h>

#include "nordic_common.h"
#include "softdevice_handler.h"
#include "nrf.h"
#include "nrf_soc.h"
#include "nrf_adc.h"
#include "nrf_gpio.h"
#include "nrf_drv_gpiote.h"
#include "nrf_ecb.h"
#include "app_util.h"
#include "app_error.h"
#include "app_timer.h"
#include "ble.h"
#include "ble_db_discovery.h"

#include "aes.h"

#if TRACE_UART
#include "app_uart.h"
#define UART_TX_BUF_SIZE             128                                          /**< UART TX buffer size. */
#define UART_RX_BUF_SIZE             1                                            /**< UART RX buffer size. */
#define trace_log                    printf                                       /**< UART print. */
#else
#define trace_log(...)                                                            /**< Dummy UART print. */
#endif

#define PIN_FORWARD                  1
#define PIN_BACKWARDS                2
#define PIN_LEFT                     3
#define PIN_RIGHT                    5
#define PIN_LIGHTS                   6
#define PIN_TURBO                    7
#define PIN_TURBO_LED                8
#define PIN_BATT_LED                 12
#define PIN_CAR_BATT_LED             15

#define PIN_TURBO_LED_MASK           (1<<PIN_TURBO_LED)
#define PIN_CAR_BATT_LED_MASK        (1<<PIN_CAR_BATT_LED)
#define LEDS_STATE_ALL_MASK          (PIN_TURBO_LED_MASK|PIN_CAR_BATT_LED_MASK)

#define DEAD_BEEF                    0xDEADBEEF                                   /**< Value used as error code on stack dump, can be used to identify stack location on stack unwind. */

#define APP_TIMER_PRESCALER          0                                            /**< Value of the RTC1 PRESCALER register. */
#define APP_TIMER_OP_QUEUE_SIZE      3                                            /**< Size of timer operation queues. */

#define LED_BLINK_INTERVAL           APP_TIMER_TICKS(200, APP_TIMER_PRESCALER)    /**< This value corresponds to 200 miliseconds. */
#define BATTERY_LEVEL_MEAS_INTERVAL  APP_TIMER_TICKS(300000, APP_TIMER_PRESCALER) /**< Battery level measurement interval (ticks). This value corresponds to 5 minutes. */
#define BTN_DEBOUNCE_INTERVAL        APP_TIMER_TICKS(500, APP_TIMER_PRESCALER)    /**< This value corresponds to 500 miliseconds. */

#define ADC_REF_VBG_IN_MILLIVOLTS    1200                                         /**< Value in millivolts for voltage used as reference in ADC conversion on NRF51. */
#define ADC_INPUT_PRESCALER          3                                            /**< Input prescaler for ADC convestion on NRF51. */
#define ADC_RES_10BIT                1024                                         /**< Maximum digital value for 10-bit ADC conversion. */

#define SERVICE_UUID_FFF0            0xFFF0                                       /**< Unknown Service */
#define CONTROL_SERVICE_UUID_BASE    {0x00, 0x96, 0x12, 0x16, 0x54, 0x92, 0x75, 0xb5, 0xa2, 0x45, 0xfd, 0xab, 0x39, 0xc4, 0x4b, 0xd4} /**< Generic Access */
#define CONTROL_CHARACTERISTIC_UUID  0xC439                                       /**< Unknown Characteristic - Control (WRITE, WRITE NO RESPONSE) */
#define BATTERY_SERVICE_UUID_BASE    {0x01, 0x96, 0x12, 0x16, 0x54, 0x92, 0x75, 0xb5, 0xa2, 0x45, 0xfd, 0xab, 0x39, 0xc4, 0x4b, 0xd4} /**< Generic Access */
#define BATTERY_CHARACTERISTIC_UUID  0xC439                                       /**< Unknown Characteristic - Battery (NOTIFY) */

#define TX_POWER_LEVEL               (4)                                          /**< TX Power Level value. This will be used to set the radio transmit power. */

static ble_db_discovery_t            m_ble_db_discovery;                          /**< Structure used for Database Discovery module. */

static uint16_t                      m_conn_handle;                               /**< Connection handle as provided by the SoftDevice. */
static uint16_t                      m_control_handle;                            /**< Handle of the control characteristic as provided by a discovery. */
static uint16_t                      m_battery_handle;                            /**< Handle of the battery characteristic as provided by a discovery. */

static bool                          can_send_cmd;                                /**< ... */
static uint8_t                       m_light_on;                                  /**< ... */
static uint32_t                      m_light_on_last_tick;                        /**< ... */
static uint8_t                       m_turbo_on;                                  /**< ... */
static uint32_t                      m_turbo_on_last_tick;                        /**< ... */

struct AES_ctx                       m_ctx;                                       /**< ... */


static const uint8_t m_aes_key[16] = { 0x34, 0x52, 0x2A, 0x5B, 0x7A, 0x6E, 0x49, 0x2C, 0x08, 0x09, 0x0A, 0x9D, 0x8D, 0x2A, 0x23, 0xF8 };

static const ble_gap_scan_params_t m_scan_params =
{
    .active      = 1,                                                             /**< If 1, performe active scanning (scan requests). */
    .selective   = 0,                                                             /**< If 1, ignore unknown devices (non whitelisted). */
    .p_whitelist = NULL,                                                          /**< */
    .interval    = 0x00A0,                                                        /**< Determines scan interval in units of 0.625 millisecond. */
    .window      = 0x0050,                                                        /**< Determines scan window in units of 0.625 millisecond. */
    .timeout     = 0x0000                                                         /**< No timeout. */
};

static const ble_gap_conn_params_t m_connection_params =
{
    .min_conn_interval = MSEC_TO_UNITS(500, UNIT_1_25_MS),                        /**< Minimum acceptable connection interval in units of 1.25 ms. */
    .max_conn_interval = MSEC_TO_UNITS(1000, UNIT_1_25_MS),                       /**< Maximum acceptable connection interval in units of 1.25 ms. */
    .slave_latency = 0,                                                           /**< Slave latency. */
    .conn_sup_timeout = MSEC_TO_UNITS(4000, UNIT_10_MS)                           /**< Connection supervisory timeout (4 seconds). */
};


APP_TIMER_DEF(m_battery_timer_id);                                                /**< Battery timer. */
APP_TIMER_DEF(m_leds_timer_id);                                                   /**< ... */


/** @brief Callback function for asserts in the SoftDevice.
 *
 * @details This function will be called in case of an assert in the SoftDevice.
 *
 * @warning This handler is an example only and does not fit a final product. You need to analyze
 *          how your product is supposed to react in case of Assert.
 * @warning On assert from the SoftDevice, the system can only recover on reset.
 *
 * @param[in] line_num   Line number of the failing ASSERT call.
 * @param[in] file_name  File name of the failing ASSERT call.
 */
void assert_nrf_callback(uint16_t line_num, const uint8_t *p_file_name)
{
    trace_log("assert_nrf_callback\r\n");
    trace_log("File name: %s\r\n", (const char*)p_file_name);
    trace_log("Line number: %u\r\n", line_num);
    app_error_handler(DEAD_BEEF, line_num, p_file_name);
}


/** @brief Function to start scanning.
 */
static void scan_start(void)
{
    uint32_t err_code;

    err_code = sd_ble_gap_scan_start(&m_scan_params);
    APP_ERROR_CHECK(err_code);

    m_light_on = false;
    m_turbo_on = false;
    m_conn_handle = BLE_CONN_HANDLE_INVALID;
    m_control_handle = BLE_GATT_HANDLE_INVALID;
    m_battery_handle = BLE_GATT_HANDLE_INVALID;
    nrf_gpio_pin_clear(PIN_TURBO_LED);
    nrf_gpio_pin_clear(PIN_CAR_BATT_LED);

    app_timer_start(m_leds_timer_id, LED_BLINK_INTERVAL, NULL);
}



/** @brief Function to get the current battery voltage in milivolts.
 *
 * @return Battery voltage in milivolts.
 */
static uint16_t get_battery_milivolts()
{
    uint16_t battery_mv;

    NRF_ADC->CONFIG = (ADC_CONFIG_RES_10bit << ADC_CONFIG_RES_Pos) |
                      (ADC_CONFIG_INPSEL_SupplyOneThirdPrescaling << ADC_CONFIG_INPSEL_Pos) |
                      (ADC_CONFIG_REFSEL_VBG << ADC_CONFIG_REFSEL_Pos) |
                      (ADC_CONFIG_PSEL_Disabled << ADC_CONFIG_PSEL_Pos) |
                      (ADC_CONFIG_EXTREFSEL_None << ADC_CONFIG_EXTREFSEL_Pos);
    NRF_ADC->EVENTS_END = 0;
    NRF_ADC->ENABLE = ADC_ENABLE_ENABLE_Enabled;

    NRF_ADC->EVENTS_END = 0;
    NRF_ADC->TASKS_START = 1;

    while (!NRF_ADC->EVENTS_END);

    battery_mv = ((NRF_ADC->RESULT * ADC_INPUT_PRESCALER * ADC_REF_VBG_IN_MILLIVOLTS) / ADC_RES_10BIT);
    trace_log("battery_mv: %u\r\n", battery_mv);

    NRF_ADC->EVENTS_END = 0;
    NRF_ADC->TASKS_STOP = 1;
    NRF_ADC->ENABLE = ADC_ENABLE_ENABLE_Disabled;

    return battery_mv;
}


/** @brief Function for handling the Battery measurement timer timeout.
 *
 * @details This function will be called each time the battery level measurement timer expires.
 *
 * @param[in] p_context  Pointer used for passing some arbitrary information (context) from the
 *                       app_start_timer() call to the timeout handler.
 */
static void battery_level_meas_timeout_handler(void *p_context)
{
    uint8_t battery_percent;
    uint16_t battery_mv;
    UNUSED_PARAMETER(p_context);

    battery_mv = get_battery_milivolts();
    battery_percent = battery_level_in_percent(battery_mv);
    if (battery_percent <= 10) {
        nrf_gpio_pin_set(PIN_BATT_LED);
    }
}


/** @brief Function for handling Tx complete event.
 *
 * @param[in] p_ble_evt  Pointer to the BLE event received.
 */
static void on_tx_complete(const ble_evt_t *p_ble_evt)
{
    if ((m_conn_handle != BLE_CONN_HANDLE_INVALID) && (m_conn_handle == p_ble_evt->evt.common_evt.conn_handle))
    {
        can_send_cmd = true;
    }
}


/** @brief Function for handling Handle Value Notification received from the SoftDevice.
 *
 * @param[in] p_ble_evt  Pointer to the BLE event received.
 */
static void on_hvx(const ble_evt_t *p_ble_evt)
{
    // HVX can only occur from client sending.
    if ((m_battery_handle != BLE_GATT_HANDLE_INVALID) && (p_ble_evt->evt.gattc_evt.params.hvx.handle == m_battery_handle))
    {
        if (p_ble_evt->evt.gattc_evt.params.hvx.len == 16)
        {
            uint8_t data[16];
            memcpy(data, p_ble_evt->evt.gattc_evt.params.hvx.data, 16);
            AES_ECB_decrypt(&m_ctx, data);
            if ((data[1] == 'V') && (data[2] == 'B') && (data[3] == 'T'))
            {
                uint8_t level_bat = data[4];
                trace_log("car battery: %u\r\n", level_bat);
                if (level_bat <= 10)
                {
                    nrf_gpio_pin_set(PIN_CAR_BATT_LED);
                }
            }
        }
    }
}


/** @brief Reads an advertising report and checks if the advertising name is what we want.
 *
 * @param[in] p_adv_report  Pointer to the advertisement report.
 *
 * @retval true if the name in the advertisement report. Otherwise false.
 */
static bool is_car_name(const ble_gap_evt_adv_report_t *p_adv_report)
{
    uint32_t index = 0;
    uint8_t *p_data = (uint8_t*)p_adv_report->data;

    while (index < p_adv_report->dlen)
    {
        uint8_t field_length = p_data[index];
        uint8_t field_type = p_data[index + 1];
        if ((field_type == BLE_GAP_AD_TYPE_SHORT_LOCAL_NAME) || (field_type == BLE_GAP_AD_TYPE_COMPLETE_LOCAL_NAME))
        {
            // validate size?
            const char *s =  (const char*)&p_data[index + 2];
            if (strncmp(s, "QCAR", 4) == 0)
            {
                return true;
            }
        }
        index += field_length + 1;
    }
    return false;
}


/** @brief Function for handling the Application's BLE Stack events.
 *
 * @param[in] p_ble_evt  Bluetooth stack event.
 */
static void on_ble_evt(ble_evt_t *p_ble_evt)
{
    uint32_t err_code;
    const ble_gap_evt_t *p_gap_evt = &p_ble_evt->evt.gap_evt;

    switch (p_ble_evt->header.evt_id)
    {
        case BLE_GAP_EVT_ADV_REPORT:
        {
            const ble_gap_evt_adv_report_t *p_adv_report = &p_gap_evt->params.adv_report;
            if (is_car_name(p_adv_report))
            {
                // scan is automatically stopped by the connect
                err_code = sd_ble_gap_connect(&p_adv_report->peer_addr, &m_scan_params, &m_connection_params);
                APP_ERROR_CHECK(err_code);
            }
            break;
        }

        case BLE_GAP_EVT_CONNECTED:
            m_conn_handle = p_gap_evt->conn_handle;
            // start discovery of services. The NUS Client waits for a discovery result
            err_code = ble_db_discovery_start(&m_ble_db_discovery, p_gap_evt->conn_handle);
            APP_ERROR_CHECK(err_code);
            break;

        case BLE_GAP_EVT_DISCONNECTED:
            scan_start();
            break;

        case BLE_GAP_EVT_TIMEOUT:
            trace_log("BLE_GAP_EVT_TIMEOUT\r\n");
            if (p_gap_evt->params.timeout.src == BLE_GAP_TIMEOUT_SRC_SCAN)
            {
                scan_start();
            }
            break;

        case BLE_GAP_EVT_SEC_PARAMS_REQUEST:
            // Pairing not supported
            trace_log("BLE_GAP_EVT_SEC_PARAMS_REQUEST\r\n");
            err_code = sd_ble_gap_sec_params_reply(p_gap_evt->conn_handle, BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP, NULL, NULL);
            APP_ERROR_CHECK(err_code);
            break;

        case BLE_GAP_EVT_CONN_PARAM_UPDATE_REQUEST:
            // Accepting parameters requested by peer.
            trace_log("BLE_GAP_EVT_CONN_PARAM_UPDATE_REQUEST\r\n");
            err_code = sd_ble_gap_conn_param_update(p_gap_evt->conn_handle, &p_gap_evt->params.conn_param_update_request.conn_params);
            APP_ERROR_CHECK(err_code);
            break;

        case BLE_GATTC_EVT_HVX:
            on_hvx(p_ble_evt);
            break;

        case BLE_EVT_TX_COMPLETE:
            on_tx_complete(p_ble_evt);
            break;

        default:
            // No implementation needed
            break;
    }
}


/** @brief Function for dispatching a BLE stack event to all modules with a BLE stack event handler.
 *
 * @details This function is called from the BLE Stack event interrupt handler after a BLE stack
 *          event has been received.
 *
 * @param[in] p_ble_evt  Bluetooth stack event.
 */
static void ble_evt_dispatch(ble_evt_t *p_ble_evt)
{
    on_ble_evt(p_ble_evt);
    ble_db_discovery_on_ble_evt(&m_ble_db_discovery, p_ble_evt);
}


/** @brief Function for starting application timers.
 */
static void application_timers_start(void)
{
    uint32_t err_code;
    err_code = app_timer_start(m_battery_timer_id, BATTERY_LEVEL_MEAS_INTERVAL, NULL);
    APP_ERROR_CHECK(err_code);
}


/** @brief Function for creating a TX message for writing a CCCD.
 *
 * @param[in] conn_handle  Connection handle on which to perform the configuration.
 * @param[in] handle_cccd  Handle of the CCCD.
 * @param[in] enable       Enable or disable GATTC notifications.
 *
 * @retval NRF_SUCCESS              If the message was created successfully.
 * @retval NRF_ERROR_INVALID_PARAM  If one of the input parameters was invalid.
 */
static uint32_t cccd_configure(uint16_t conn_handle, uint16_t cccd_handle, bool enable)
{
    uint8_t buf[BLE_CCCD_VALUE_LEN];

    buf[0] = enable ? BLE_GATT_HVX_NOTIFICATION : 0;
    buf[1] = 0;

    const ble_gattc_write_params_t write_params = {
        .write_op = BLE_GATT_OP_WRITE_REQ,
        .flags    = BLE_GATT_EXEC_WRITE_FLAG_PREPARED_WRITE,
        .handle   = cccd_handle,
        .offset   = 0,
        .len      = sizeof(buf),
        .p_value  = buf
    };

    return sd_ble_gattc_write(conn_handle, &write_params);
}


/** @brief Function for handling DB services.
 *
 * @param[in] p_evt  Pointer to the event received from the database discovery module.
 */
static void db_discovery_evt_handler(ble_db_discovery_evt_t *p_evt)
{
    if (p_evt->evt_type == BLE_DB_DISCOVERY_COMPLETE)
    {
        if (p_evt->params.discovered_db.srv_uuid.uuid == SERVICE_UUID_FFF0 && p_evt->params.discovered_db.srv_uuid.type == BLE_UUID_TYPE_BLE)
        {
            uint8_t i;
            for (i = 0; i < p_evt->params.discovered_db.char_count; i++)
            {
                ble_gatt_db_char_t *p_characteristic = &(p_evt->params.discovered_db.charateristics[i]);
                ble_uuid_t *p_uuid = &(p_characteristic->characteristic.uuid);
                if ((p_uuid->uuid == CONTROL_CHARACTERISTIC_UUID) && (p_uuid->type == 0x02))
                {
                    m_control_handle = p_characteristic->characteristic.handle_value;
                }
                else if ((p_uuid->uuid == BATTERY_CHARACTERISTIC_UUID) && (p_uuid->type == 0x03))
                {
                    m_battery_handle = p_characteristic->characteristic.handle_value;
                    cccd_configure(m_conn_handle, p_characteristic->cccd_handle, true);
                }
            }
        }
    }
}


/** @brief Function for starting all services needed.
 */
static void my_services_init(void)
{
    uint8_t uuid_type;
    uint32_t err_code;
    ble_uuid_t uuid_fff0;
    const ble_uuid128_t control_uuid = {CONTROL_SERVICE_UUID_BASE};
    const ble_uuid128_t battery_uuid = {BATTERY_SERVICE_UUID_BASE};

    // Add service
    err_code = sd_ble_uuid_vs_add(&control_uuid, &uuid_type);
    APP_ERROR_CHECK(err_code);

    err_code = sd_ble_uuid_vs_add(&battery_uuid, &uuid_type);
    APP_ERROR_CHECK(err_code);

    // Discovery Database module
    err_code = ble_db_discovery_init();
    APP_ERROR_CHECK(err_code);

    uuid_fff0.type = BLE_UUID_TYPE_BLE;
    uuid_fff0.uuid = SERVICE_UUID_FFF0;
    err_code = ble_db_discovery_evt_register(&uuid_fff0, db_discovery_evt_handler);
    APP_ERROR_CHECK(err_code);

    // AES
    AES_init_ctx(&m_ctx, m_aes_key);
}


/** @brief Function for initializing the BLE stack.
 *
 * @details Initializes the SoftDevice and the BLE event interrupt.
 */
static void ble_stack_init(void)
{
    uint32_t err_code;
    ble_enable_params_t ble_enable_params;

    // Initialize the SoftDevice handler module
    SOFTDEVICE_HANDLER_INIT(NRF_CLOCK_LFCLKSRC_XTAL_20_PPM, NULL);

    // Enable BLE stack
    memset(&ble_enable_params, 0, sizeof(ble_enable_params));

    ble_enable_params.gatts_enable_params.service_changed = false;
    ble_enable_params.gap_enable_params.role = BLE_GAP_ROLE_CENTRAL;
    err_code = sd_ble_enable(&ble_enable_params);
    APP_ERROR_CHECK(err_code);

    // Register with the SoftDevice handler module for BLE events
    err_code = softdevice_ble_evt_handler_set(ble_evt_dispatch);
    APP_ERROR_CHECK(err_code);
}


/** @brief Function for the GAP initialization.
 */
static void gap_params_init(void)
{
    uint32_t err_code;
    err_code = sd_ble_gap_tx_power_set(TX_POWER_LEVEL);
    APP_ERROR_CHECK(err_code);
}


/** @brief Handle events from leds timer.
 *
 * @param[in] p_context  parameter registered in timer start function.
 */
static void leds_timer_handler(void *p_context)
{
    UNUSED_PARAMETER(p_context);

    if ((m_control_handle == BLE_GATT_HANDLE_INVALID) && (m_battery_handle == BLE_GATT_HANDLE_INVALID))
    {
        uint32_t gpio_state = NRF_GPIO->OUT;
        uint32_t blink_mask = m_conn_handle == BLE_CONN_HANDLE_INVALID ? LEDS_STATE_ALL_MASK : PIN_CAR_BATT_LED_MASK;
        NRF_GPIO->OUTSET = ((blink_mask) & ~gpio_state);
        NRF_GPIO->OUTCLR = (LEDS_STATE_ALL_MASK & gpio_state);
        app_timer_start(m_leds_timer_id, LED_BLINK_INTERVAL, NULL);
    }
    else {
        // All services found, we can stop blink and enable sending commands!
        uint32_t gpio_state = NRF_GPIO->OUT;
        NRF_GPIO->OUTCLR = (LEDS_STATE_ALL_MASK & gpio_state);
        can_send_cmd = true;
    }
}


/** @brief Function for the Timer initialization.
 *
 * @details Initializes the timer module. This creates and starts application timers.
 */
static void timers_init(void)
{
    uint32_t err_code;

    // Initialize timer module
    APP_TIMER_INIT(APP_TIMER_PRESCALER, APP_TIMER_OP_QUEUE_SIZE, false);

    // Create timers
    err_code = app_timer_create(&m_battery_timer_id, APP_TIMER_MODE_REPEATED, battery_level_meas_timeout_handler);
    APP_ERROR_CHECK(err_code);

    err_code = app_timer_create(&m_leds_timer_id, APP_TIMER_MODE_SINGLE_SHOT, leds_timer_handler);
    APP_ERROR_CHECK(err_code);
}


#if TRACE_UART
/** @brief Function for handling a UART error.
 *
 * @param[in] p_event  event happened on UART module.
 */
static void uart_event_handler(app_uart_evt_t *p_event)
{
    switch (p_event->evt_type)
    {
        case APP_UART_COMMUNICATION_ERROR:
            APP_ERROR_HANDLER(p_event->data.error_communication);
            break;

        case APP_UART_FIFO_ERROR:
            APP_ERROR_HANDLER(p_event->data.error_code);
            break;

        default:
            break;
    }
}
#endif


#if TRACE_UART
/** @brief Function for initializing UART logging interface.
 */
static void trace_init(void)
{
    uint32_t err_code;

    const app_uart_comm_params_t comm_params =
    {
        UART0_CONFIG_PSEL_RXD,
        UART0_CONFIG_PSEL_TXD,
        UART0_CONFIG_PSEL_RTS,
        UART0_CONFIG_PSEL_CTS,
        APP_UART_FLOW_CONTROL_DISABLED,
        false,
        UART_BAUDRATE_BAUDRATE_Baud115200
    };

    APP_UART_FIFO_INIT(&comm_params,
                       UART_RX_BUF_SIZE,
                       UART_TX_BUF_SIZE,
                       uart_event_handler,
                       APP_IRQ_PRIORITY_LOW,
                       err_code);
    APP_ERROR_CHECK(err_code);
}
#else
#define trace_init(...)
#endif


/** @brief Led button handler.
 *
 * @param[in] pin  ...
 * @param[in] action  ...
 */
void in_light_handler(nrf_drv_gpiote_pin_t pin, nrf_gpiote_polarity_t action)
{
    uint32_t ticks;
    UNUSED_PARAMETER(pin);
    UNUSED_PARAMETER(action);

    app_timer_cnt_get(&ticks);
    if (ticks - m_light_on_last_tick >= BTN_DEBOUNCE_INTERVAL)
    {
        m_light_on = !m_light_on;
        m_light_on_last_tick = ticks;
    }
}


/** @brief Turbo button handler.
 *
 * @param[in] pin  ...
 * @param[in] action  ...
 */
void in_turbo_handler(nrf_drv_gpiote_pin_t pin, nrf_gpiote_polarity_t action)
{
    uint32_t ticks;
    UNUSED_PARAMETER(pin);
    UNUSED_PARAMETER(action);

    if (m_control_handle == BLE_GATT_HANDLE_INVALID) return;

    app_timer_cnt_get(&ticks);
    if (ticks - m_turbo_on_last_tick >= BTN_DEBOUNCE_INTERVAL)
    {
        m_turbo_on = !m_turbo_on;
        if (m_turbo_on) nrf_gpio_pin_set(PIN_TURBO_LED);
        else nrf_gpio_pin_clear(PIN_TURBO_LED);
        m_turbo_on_last_tick = ticks;
    }
}


/** @brief Function for initializing the gpio.
 */
static void gpio_init(void)
{
    uint32_t i;
    ret_code_t err_code;
    const nrf_drv_gpiote_in_config_t in_lights = {
        .is_watcher = false,
        .hi_accuracy = true,
        .pull = NRF_GPIO_PIN_PULLUP,
        .sense = NRF_GPIOTE_POLARITY_TOGGLE,
    };
    const nrf_drv_gpiote_in_config_t in_turbo = {
        .is_watcher = false,
        .hi_accuracy = true,
        .pull = NRF_GPIO_PIN_PULLUP,
        .sense = NRF_GPIOTE_POLARITY_TOGGLE,
    };

    err_code = nrf_drv_gpiote_init();
    APP_ERROR_CHECK(err_code);

    for (i = 0; i < 31; i++) {
        nrf_gpio_cfg_input(i, NRF_GPIO_PIN_NOPULL);
    }

    nrf_gpio_cfg_input(PIN_FORWARD, NRF_GPIO_PIN_PULLUP);
    nrf_gpio_cfg_input(PIN_BACKWARDS, NRF_GPIO_PIN_PULLUP);
    nrf_gpio_cfg_input(PIN_LEFT, NRF_GPIO_PIN_PULLUP);
    nrf_gpio_cfg_input(PIN_RIGHT, NRF_GPIO_PIN_PULLUP);

    err_code = nrf_drv_gpiote_in_init(PIN_LIGHTS, &in_lights, in_light_handler);
    APP_ERROR_CHECK(err_code);
    nrf_drv_gpiote_in_event_enable(PIN_LIGHTS, true);

    err_code = nrf_drv_gpiote_in_init(PIN_TURBO, &in_turbo, in_turbo_handler);
    APP_ERROR_CHECK(err_code);
    nrf_drv_gpiote_in_event_enable(PIN_TURBO, true);

    nrf_gpio_cfg_output(PIN_TURBO_LED);
    nrf_gpio_pin_clear(PIN_TURBO_LED);
    nrf_gpio_cfg_output(PIN_BATT_LED);
    nrf_gpio_pin_set(PIN_BATT_LED);
    nrf_gpio_cfg_output(PIN_CAR_BATT_LED);
    nrf_gpio_pin_clear(PIN_CAR_BATT_LED);
}


/** @brief Function for performing a Write procedure.
 *
 * @param[in] conn_handle   Handle of the connection on which to perform the write operation.
 * @param[in] write_handle  Handle of the attribute to be written.
 * @param[in] p_value       Data to be written.
 * @param[in] length        Length of data to be written.
 *
 * @return      NRF_SUCCESS on success, otherwise an error code.
 */
static uint32_t control_cmd_send(uint16_t conn_handle, uint16_t write_handle, uint8_t *p_value, uint16_t length)
{
    const ble_gattc_write_params_t write_params = {
        .write_op = BLE_GATT_OP_WRITE_CMD,
        .flags    = BLE_GATT_EXEC_WRITE_FLAG_PREPARED_WRITE,
        .handle   = write_handle,
        .offset   = 0,
        .len      = length,
        .p_value  = p_value
    };
    return sd_ble_gattc_write(conn_handle, &write_params);
}


/** @brief Function for handling car control.
 */
static void control_car()
{
    if ((m_conn_handle != BLE_CONN_HANDLE_INVALID) && (m_control_handle != BLE_GATT_HANDLE_INVALID))
    {
        if (can_send_cmd)
        {
            uint32_t err_code;
            nrf_ecb_hal_data_t ecb_data;

            memcpy(ecb_data.key, m_aes_key, SOC_ECB_KEY_LENGTH);

            memset(ecb_data.cleartext, 0x00, SOC_ECB_CLEARTEXT_LENGTH);
            ecb_data.cleartext[1] = 0x43; // 'C'
            ecb_data.cleartext[2] = 0x54; // 'T'
            ecb_data.cleartext[3] = 0x4C; // 'L'
            ecb_data.cleartext[4] = !nrf_gpio_pin_read(PIN_FORWARD);
            ecb_data.cleartext[5] = !nrf_gpio_pin_read(PIN_BACKWARDS);
            ecb_data.cleartext[6] = !nrf_gpio_pin_read(PIN_LEFT);
            ecb_data.cleartext[7] = !nrf_gpio_pin_read(PIN_RIGHT);
            ecb_data.cleartext[8] = !m_light_on;
            ecb_data.cleartext[9] = m_turbo_on ?  0x64 : 0x50;

            err_code = sd_ecb_block_encrypt(&ecb_data);
            if (err_code == NRF_SUCCESS)
            {
                err_code = control_cmd_send(m_conn_handle, m_control_handle, ecb_data.ciphertext, 16);
                if (err_code == NRF_SUCCESS)
                {
                    can_send_cmd = false;
                }
            }
        }
    }
}


/** @brief Function for the Power manager.
 */
static void power_manage(void)
{
    uint32_t err_code = sd_app_evt_wait();
    APP_ERROR_CHECK(err_code);
}


/** @brief Function for application main entry.
 */
int main(void)
{
    // Initialize
    gpio_init();
    trace_init();
    timers_init();
    ble_stack_init();
    gap_params_init();
    my_services_init();

    // Start execution
    application_timers_start();
    scan_start();
    nrf_gpio_pin_clear(PIN_BATT_LED);

    // Set low power mode
    sd_power_dcdc_mode_set(NRF_POWER_DCDC_ENABLE);
    sd_power_mode_set(NRF_POWER_MODE_LOWPWR);

    // Enter main loop
    for (;;)
    {
        control_car();
        power_manage();
    }
}
