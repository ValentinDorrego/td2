// lora_rx.h - recibe del transmisor con el E22
//
// E22 TXD -> PA10    M0 -> PB8
// E22 RXD -> PA9     M1 -> PC7
// E22 AUX -> PA8

#ifndef INC_LORA_RX_H_
#define INC_LORA_RX_H_

// llamar antes de osKernelStart()
void LoraRx_Init(void);

#endif /* INC_LORA_RX_H_ */
