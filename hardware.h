// Hardware-specific definitions
// (C) 2012 Nonolith Labs
// Authors:
//	Kevin Mehall
//	Ian Daniher
// Licensed under the terms of the GNU GPLv3+


// MCP4922 flags
#define DACFLAG_CHANNEL (1<<3)
#define DACFLAG_BUF     (1<<2)
#define DACFLAG_NO_MULT_REF (1<<1)
#define DACFLAG_ENABLE  (1<<0)    

// DAC-specific pinmappings
#define DAC_SHDN  (1 << 0)
#define LDAC	(1 << 2) 
#define CS	(1 << 3)
#define SCK (1 << 5)
#define TXD1 (1 << 7)

// PORTC is mapped to VPORT0 for speed
inline void CS_LO(void) ATTR_ALWAYS_INLINE;
inline void CS_LO(void){VPORT0.OUT &= ~CS;}
inline void CS_HI(void) ATTR_ALWAYS_INLINE;
inline void CS_HI(void){VPORT0.OUT |= CS;}


// generic pinmappings, CEE v2b2 (single SMU on channel A; see CEE repo
// branch v2b2, eagle/cee.sch). Channel B is a measure-only voltage input
// (JP2 pin 5 "IN-B", buffered and divided by 2 onto PA6/ADC-B); it has no
// output stage, so the B-side switch/enable hooks below are no-ops.
#define EN_OPA_A	(1 << 0) // PC0 -> OPA567 ENABLE
#define SWMODE_A	(1 << 1) // PC1 -> TS5A3157 IN: high = voltage feedback (SVMI)
#define ISET_A	(1 << 2) // PB2 / DACB CH0 -> OPA567 ISET (hard current limit)
#define CSA_VREF	(1 << 3) // PB3 / DACB CH1 -> MCP6N11 VREF (current zero, 1.25V)
#define TFLAG_A	(1 << 4) // PC4 <- OPA567 TFLAG (thermal)
#define IFLAG_A	(1 << 6) // PC6 <- OPA567 IFLAG (current limit)
#define CSA_EN	(1 << 1) // PD1 -> MCP6N11 EN/CAL (current sense amp enable)
#define BOOTLOAD_PIN (1 << 3) // PE3, also PROG header MOSI: low at reset = bootloader

// RGB status LED on PORTE (active high)
#define LED_BLUE  (1 << 0)
#define LED_GREEN (1 << 1)
#define LED_RED   (1 << 2)
#define LED_ALL   (LED_BLUE | LED_GREEN | LED_RED)

// Dim blue "idle" indicator: PE0 is TCE0 OC0A, so a low-duty hardware PWM
// drives it with no CPU involvement. ~2 kHz (32 MHz / 64 / 256), 3% duty.
#define LED_IDLE_DUTY 8
static inline void ledIdleInit(void){
	TCE0.CTRLA = 0;
	TCE0.CTRLB = TC_WGMODE_SINGLESLOPE_gc;
	TCE0.PER = 255;
	TCE0.CCA = LED_IDLE_DUTY;
	TCE0.CNT = 0;
	TCE0.CTRLA = TC_CLKSEL_DIV64_gc;
}
/* true: dim blue (not sampling); false: blue off (the pin falls back to PORTE.OUT, which is low). */
static inline void ledIdle(bool on){
	if (on) TCE0.CTRLB |= TC0_CCAEN_bm;
	else TCE0.CTRLB &= ~TC0_CCAEN_bm;
}

// Expansion header EXP1..EXP4 = PD2..PD5, exposed as GPIO bits 0..3
#define GPIO_SHIFT 2
#define GPIO_MASK  (0x0F << GPIO_SHIFT)

// DACB CH1 is the current-sense amplifier's reference: midscale of the
// 2.5V AREF = 1.25V, matching 2.5DIV on the ADC's negative input.
#define CSA_VREF_DAC 0x7FF

/* Set the SPDT feedback switch for the requested mode. */
inline void configChannelA(chan_mode state) ATTR_ALWAYS_INLINE;
inline void configChannelA(chan_mode state){
	switch (state) {
		case SVMI: // source voltage, measure current: feedback from the output
		case CALIBRATE:
			PORTC.OUTSET = SWMODE_A;
			break;
		case SIMV: // source current, measure voltage: feedback from the CSA
		case DISABLED: // high impedance (OPA567 also disabled)
			PORTC.OUTCLR = SWMODE_A;
			break;
	}
}

inline void configChannelB(chan_mode state) ATTR_ALWAYS_INLINE;
inline void configChannelB(chan_mode state){
	(void) state; // no output stage on channel B
}

inline void enableOutA(chan_mode state) ATTR_ALWAYS_INLINE;
inline void enableOutA(chan_mode state){
	switch (state) {
		case SVMI:
		case SIMV:
			PORTC.OUTSET = EN_OPA_A;
			break;
		case DISABLED:
		case CALIBRATE:
			PORTC.OUTCLR = EN_OPA_A;
			break;
	}
}

inline void enableOutB(chan_mode state) ATTR_ALWAYS_INLINE;
inline void enableOutB(chan_mode state){
	(void) state; // no output stage on channel B
}
