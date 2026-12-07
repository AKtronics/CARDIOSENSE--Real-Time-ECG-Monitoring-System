#ifndef BLUETOOTH_H
#define BLUETOOTH_H

//adding config and packet
#include "config.h"
#include "packet.h"

//initialize bluetooth
bool bluetooth_init(void);

//bluetooth connection establishment
bool bluetooth_connected(void);

//bluetooth start
bool bluetooth_start(void);

//bluetooth packet transmission
void bluetooth_send_packet(const ecg_packet_t *packet); //packet

//bluetooth close
void bluetooth_stop(void);
#endif