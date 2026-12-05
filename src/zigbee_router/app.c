/***************************************************************************//**
 * @file app.c
 * @brief Callbacks implementation and application specific code.
 *******************************************************************************
 * # License
 * <b>Copyright 2025 Silicon Laboratories Inc. www.silabs.com</b>
 *******************************************************************************
 *
 * The licensor of this software is Silicon Laboratories Inc. Your use of this
 * software is governed by the terms of Silicon Labs Master Software License
 * Agreement (MSLA) available at
 * www.silabs.com/about-us/legal/master-software-license-agreement. This
 * software is distributed to you in Source Code format and is governed by the
 * sections of the MSLA applicable to Source Code.
 *
 ******************************************************************************/

#include <string.h>
#include "app/framework/include/af.h"
#ifdef SL_COMPONENT_CATALOG_PRESENT
#include "sl_component_catalog.h"
#endif

#ifdef SL_CATALOG_ZIGBEE_NETWORK_TEST_PRESENT
#include "network_test_config.h"
#endif //SL_CATALOG_ZIGBEE_NETWORK_TEST_PRESENT

#if (LARGE_NETWORK_TESTING == 0)

#include "btl_interface.h"
#include "network-steering.h"
#include "stack/include/zigbee-device-stack.h"
#include "app/framework/plugin/basic/basic.h"

#if defined(SL_CATALOG_LED0_PRESENT)
#include "sl_led.h"
#include "sl_simple_led_instances.h"

#define led_turn_on(led) sl_led_turn_on(led)
#define led_turn_off(led) sl_led_turn_off(led)
#define led_toggle(led) sl_led_toggle(led)
#define COMMISSIONING_STATUS_LED (&sl_led_led0)
#else // !SL_CATALOG_LED0_PRESENT
#define led_turn_on(led)
#define led_turn_off(led)
#define led_toggle(led)
#endif // SL_CATALOG_LED0_PRESENT

#if defined(SL_CATALOG_SIMPLE_BUTTON_PRESENT)
#include "sl_simple_button.h"
#include "sl_simple_button_instances.h"
#include "stack/include/source-route.h"

#define BUTTON_LONG_PRESS_TIME_MS 5000
#define PERMIT_JOIN_TIMEOUT_SEC 180

static bool button_long_press = false;
static sl_zigbee_af_event_t button_event;
static bool source_route_discovery_off = false;
#endif // SL_CATALOG_SIMPLE_BUTTON_PRESENT

#define NWK_STEERING_COOLDOWN_MS 10000

static sl_zigbee_af_event_t commissioning_event;

//---------------
// Event handlers

static void commissioning_event_handler(sl_zigbee_af_event_t *event)
{
  (void)event;

  led_turn_on(COMMISSIONING_STATUS_LED);

  if (sl_zigbee_af_network_state() != SL_ZIGBEE_JOINED_NETWORK) {
    sl_status_t status = sl_zigbee_af_network_steering_start();
    sl_zigbee_app_debug_println("Join network start: 0x%X", status);
  }
}

#if defined(SL_CATALOG_SIMPLE_BUTTON_PRESENT)
static void button_event_handler(sl_zigbee_af_event_t *event)
{
  (void)event;

  sl_zigbee_network_status_t state = sl_zigbee_af_network_state();

  if (state == SL_ZIGBEE_JOINED_NETWORK) {
    if (button_long_press) {
      sl_zigbee_app_debug_println("Btn long press: nwk up: leave network");
      sl_zigbee_leave_network(SL_ZIGBEE_LEAVE_NWK_WITH_NO_OPTION);
    } else {
      if (source_route_discovery_off) {
        source_route_discovery_off = false;
        sl_zigbee_app_debug_println("Btn press: nwk up: enable src route disc");
        sl_zigbee_set_source_route_discovery_mode(SL_ZIGBEE_SOURCE_ROUTE_DISCOVERY_ON);
      } else {
        source_route_discovery_off = true;
        sl_zigbee_app_debug_println("Btn press: nwk up: disable src route disc");
        sl_zigbee_set_source_route_discovery_mode(SL_ZIGBEE_SOURCE_ROUTE_DISCOVERY_OFF);
      }
    }
  } else if (state == SL_ZIGBEE_NO_NETWORK) {
    if (button_long_press) {
      sl_zigbee_app_debug_println("Btn long press: nwk down: reboot btl");
      bootloader_rebootAndInstall();
    } else {
      if (sl_zigbee_af_event_is_scheduled(&commissioning_event)) {
        sl_zigbee_app_debug_println("Btn press: nwk down: stop nwk steering");
        sl_zigbee_af_event_set_inactive(&commissioning_event);
      } else {
        sl_zigbee_app_debug_println("Btn press: nwk down: start nwk steering");
        sl_zigbee_af_event_set_active(&commissioning_event);
      }
    }
  }
}
#endif // SL_CATALOG_SIMPLE_BUTTON_PRESENT

//----------------------
// Implemented Callbacks

/** @brief Stack Status
 *
 * This function is called by the application framework from the stack status
 * handler.  This callbacks provides applications an opportunity to be notified
 * of changes to the stack status and take appropriate action. The framework
 * will always process the stack status after the callback returns.
 */
void sl_zigbee_af_stack_status_cb(sl_status_t status)
{
  if (status == SL_STATUS_NETWORK_DOWN) {
    led_turn_off(COMMISSIONING_STATUS_LED);
    sl_zigbee_af_event_set_delay_ms(&commissioning_event, NWK_STEERING_COOLDOWN_MS);
  } else if (status == SL_STATUS_NETWORK_UP) {
    // make some noise on start for reconnect
    // (otherwise perceived as offline until pinged)
    sl_zigbee_send_device_announcement();
    led_turn_on(COMMISSIONING_STATUS_LED);
  }
}

/** @brief Init
 * Application init function
 */
void sl_zigbee_af_main_init_cb(void)
{
  sl_zigbee_af_event_init(&commissioning_event, commissioning_event_handler);

  #if defined(SL_CATALOG_SIMPLE_BUTTON_PRESENT)
  sl_zigbee_af_isr_event_init(&button_event, button_event_handler);
  #endif // SL_CATALOG_SIMPLE_BUTTON_PRESENT

  sl_zigbee_af_event_set_active(&commissioning_event);
}

/** @brief Complete network steering.
 *
 * This callback is fired when the Network Steering plugin is complete.
 *
 * @param status On success this will be set to SL_STATUS_OK to indicate a
 * network was joined successfully. On failure this will be the status code of
 * the last join or scan attempt.
 *
 * @param totalBeacons The total number of 802.15.4 beacons that were heard,
 * including beacons from different devices with the same PAN ID.
 *
 * @param joinAttempts The number of join attempts that were made to get onto
 * an open Zigbee network.
 *
 * @param finalState The finishing state of the network steering process. From
 * this, one is able to tell on which channel mask and with which key the
 * process was complete.
 */
void sl_zigbee_af_network_steering_complete_cb(sl_status_t status,
                                               uint8_t totalBeacons,
                                               uint8_t joinAttempts,
                                               uint8_t finalState)
{
  (void)totalBeacons;
  (void)joinAttempts;
  (void)finalState;

  sl_zigbee_app_debug_println("Join network complete: 0x%X", status);

  if (status != SL_STATUS_OK) {
    led_turn_off(COMMISSIONING_STATUS_LED);
    sl_zigbee_af_event_set_delay_ms(&commissioning_event, NWK_STEERING_COOLDOWN_MS);
  }
}

/** @brief Reset To Factory Defaults
 *
 * This function is called by the Basic server plugin when a request to reset
 * to factory defaults is received. The plugin will reset attributes managed by
 * the framework to their default values. The application should perform any
 * other necessary reset-related operations in this callback, including
 * resetting any externally-stored attributes.
 *
 * @param endpoint   Ver.: always
 */
void sl_zigbee_af_basic_reset_to_factory_defaults_cb(uint8_t endpoint)
{
  (void)endpoint;

  bootloader_rebootAndInstall();
}

/** @brief
 *
 * Application framework equivalent of ::sl_zigbee_radio_needs_calibrating_handler
 */
void sl_zigbee_af_radio_needs_calibrating_cb(void)
{
  #ifndef EZSP_HOST
  sl_mac_calibrate_current_channel();
  #endif
}

#if defined(SL_CATALOG_SIMPLE_BUTTON_PRESENT)
/***************************************************************************//**
 * A callback called in interrupt context whenever a button changes its state.
 *
 * @remark Can be implemented by the application if required. This function
 * can contain the functionality to be executed in response to changes of state
 * in each of the buttons, or callbacks to appropriate functionality.
 *
 * @note The button state should not be updated in this function, it is updated
 * by specific button driver prior to arriving here
 *
   @param[out] handle             Pointer to button instance
 ******************************************************************************/
void sl_button_on_change(const sl_button_t *handle)
{
  static uint16_t button_press_time;
  uint16_t current_time = 0;
  sl_button_state_t button_state = sl_button_get_state(handle);

  if (button_state == SL_SIMPLE_BUTTON_PRESSED) {
    button_press_time = halCommonGetInt16uMillisecondTick();
  } else if (button_state == SL_SIMPLE_BUTTON_RELEASED) {
    current_time = halCommonGetInt16uMillisecondTick();
    button_long_press = (current_time - button_press_time) > BUTTON_LONG_PRESS_TIME_MS;

    sl_zigbee_af_event_set_active(&button_event);
  }
}
#endif // SL_CATALOG_SIMPLE_BUTTON_PRESENT


//----------------------
// Control4 remotes (SR250 / SR260)
//
// Right after joining or rejoining, a Control4 remote asks its PARENT router who the
// controller is:   profile 0xC25D, cluster 0x0001, EP 2 -> 2,
//                  ZCL 08 <tsn> 00 | 0800 0900 0a00   (Read Attributes 0x0008, 0x0009, 0x000A)
// Control4's own switches and dimmers answer (captured):
//                  00 <tsn> 01 | 0800 00 21 0000 | 0900 00 f0 <controller EUI64> | 0a00 00 20 02
// A router that stays silent makes an SR260 rejoin every few seconds. This router answers
// the same way, naming the Home Assistant coordinator as the controller.

#define C4_PROFILE_ID      0xC25D
#define C4_CLUSTER_ID      0x0001
#define C4_ENDPOINT        2
#define ZCL_READ_ATTRS     0x00
#define ZCL_READ_ATTRS_RSP 0x01

// The controller is the network's Trust Center (the Home Assistant coordinator). Its EUI64 is
// read from the stack's security state, so one build works on any network. The stack keeps it
// little-endian, the same byte order as on air.
static bool c4_controller_eui64(uint8_t eui64[8])
{
  sl_zigbee_current_security_state_t state;
  if (sl_zigbee_get_current_security_state(&state) != SL_STATUS_OK) {
    return false;
  }
  static const uint8_t zero[8] = { 0 };
  if (memcmp(state.trustCenterLongAddress, zero, sizeof(zero)) == 0) {
    return false;  // not known (distributed network or not joined yet)
  }
  memcpy(eui64, state.trustCenterLongAddress, 8);
  return true;
}

bool sl_zigbee_af_pre_message_received_cb(sl_zigbee_af_incoming_message_t *incomingMessage)
{
  sl_zigbee_aps_frame_t *in = incomingMessage->apsFrame;

  if (in->profileId != C4_PROFILE_ID
      || in->clusterId != C4_CLUSTER_ID
      || in->destinationEndpoint != C4_ENDPOINT
      || incomingMessage->msgLen < 5
      || incomingMessage->message[2] != ZCL_READ_ATTRS) {
    return false;  // not the Control4 identity read: normal processing
  }

  uint8_t rsp[] = {
    0x00, incomingMessage->message[1], ZCL_READ_ATTRS_RSP,  // ZCL header, same TSN
    0x08, 0x00, 0x00, 0x21, 0x00, 0x00,                     // 0x0008 uint16 = 0
    0x09, 0x00, 0x00, 0xF0,                                 // 0x0009 EUI64 = controller
    0, 0, 0, 0, 0, 0, 0, 0,
    0x0A, 0x00, 0x00, 0x20, 0x02,                           // 0x000A uint8 = 2
  };
  if (!c4_controller_eui64(&rsp[13])) {
    sl_zigbee_app_debug_println("C4 identity read from 0x%04X: Trust Center EUI64 unknown",
                                incomingMessage->source);
    return false;  // nothing to answer with: normal processing
  }

  sl_zigbee_aps_frame_t out;
  memset(&out, 0, sizeof(out));
  out.profileId = C4_PROFILE_ID;
  out.clusterId = C4_CLUSTER_ID;
  out.sourceEndpoint = C4_ENDPOINT;
  out.destinationEndpoint = in->sourceEndpoint;
  out.options = SL_ZIGBEE_APS_OPTION_RETRY;

  // The stack-level send: the framework's sl_zigbee_af_send_unicast() refuses (0x21, invalid
  // parameter) a source endpoint that is not one of this router's own ZCL endpoints.
  uint8_t aps_sequence = 0;
  sl_status_t status = sl_zigbee_send_unicast(SL_ZIGBEE_OUTGOING_DIRECT,
                                              incomingMessage->source,
                                              &out,
                                              0,  // message tag
                                              sizeof(rsp),
                                              rsp,
                                              &aps_sequence);
  sl_zigbee_app_debug_println("C4 identity reply to 0x%04X: 0x%X",
                              incomingMessage->source, status);
  return true;  // handled
}

#endif //#if (LARGE_NETWORK_TESTING == 0)
