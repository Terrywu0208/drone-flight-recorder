/* ota_agent — UART wire protocol around ota_core (app side).
 *
 * Line protocol on USART2 (docs/uart-protocol.md):
 *   OTA_BEGIN <body_len> <body_crc32 hex8> <version packed dec>
 *   D<hex...>            body bytes, up to 256 per line
 *   OTA_END              verify + write header + set pending
 * Device replies: OTA_ACK <offset> every 1024 body bytes,
 * OTA_ERROR <what> on failure, plus the [STAGE]/[PROGRESS] markers
 * from the contract. Runs as a low-priority task polling the UART;
 * the rest of the firmware keeps running during a transfer.
 */
#pragma once

void ota_agent_init(void);            /* install the progress marker hook */
void ota_agent_task(void *arg);       /* FreeRTOS task body */
