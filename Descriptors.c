/*
             LUFA Library
     Copyright (C) Dean Camera, 2011.

  dean [at] fourwalledcubicle [dot] com
           www.lufa-lib.org
*/

/*
  Copyright 2010  OBinou (obconseil [at] gmail [dot] com)
  Copyright 2011  Dean Camera (dean [at] fourwalledcubicle [dot] com)

  Permission to use, copy, modify, distribute, and sell this
  software and its documentation for any purpose is hereby granted
  without fee, provided that the above copyright notice appear in
  all copies and that both that the copyright notice and this
  permission notice and warranty disclaimer appear in supporting
  documentation, and that the name of the author not be used in
  advertising or publicity pertaining to distribution of the
  software without specific, written prior permission.

  The author disclaim all warranties with regard to this
  software, including all implied warranties of merchantability
  and fitness.  In no event shall the author be liable for any
  special, indirect or consequential damages or any damages
  whatsoever resulting from loss of use, data or profits, whether
  in an action of contract, negligence or other tortious action,
  arising out of or in connection with the use or performance of
  this software.
*/

/** \file
 *
 *  USB Device Descriptors, for library use when in USB device mode. Descriptors are special
 *  computer-readable structures which the host requests upon device enumeration, to determine
 *  the device's capabilities and functions.
 */

#include "Descriptors.h"

/** Device descriptor structure. This descriptor, located in FLASH memory, describes the overall
 *  device characteristics, including the supported USB version, control endpoint size and the
 *  number of device configurations. The descriptor is read out by the USB host when the enumeration
 *  process begins.
 */
const USB_Descriptor_Device_t PROGMEM XmegaExample_DeviceDescriptor =
{
	.Header                 = {.Size = sizeof(USB_Descriptor_Device_t), .Type = DTYPE_Device},

	.USBSpecification       = 0x0210, // bcdUSB 2.10 so hosts read the BOS descriptor (VERSION_BCD(02.10) rounds to 0x0209)
	.Class                  = USB_CSCP_VendorSpecificClass,
	.SubClass               = USB_CSCP_NoDeviceSubclass,
	.Protocol               = USB_CSCP_NoDeviceProtocol,

	.Endpoint0Size          = 64,
	.VendorID               = 0x59E3,
	.ProductID              = 0xCEE1,
	.ReleaseNumber          = 0x0202, // CEE v2b2 (VERSION_BCD float-rounds, so spell it out)

	.ManufacturerStrIndex   = 0x01,
	.ProductStrIndex        = 0x02,
	.SerialNumStrIndex      = USE_INTERNAL_SERIAL,

	.NumberOfConfigurations = 1
};

/** Configuration descriptor structure. This descriptor, located in FLASH memory, describes the usage
 *  of the device in one of its supported configurations, including information about any device interfaces
 *  and endpoints. The descriptor is read out by the USB host during the enumeration process when selecting
 *  a configuration so that the host may correctly communicate with the USB device.
 */
const USB_Descriptor_Configuration_t PROGMEM XmegaExample_ConfigurationDescriptor =
{
	.Config =
		{
			.Header                 = {.Size = sizeof(USB_Descriptor_Configuration_Header_t), .Type = DTYPE_Configuration},

			.TotalConfigurationSize = sizeof(USB_Descriptor_Configuration_t),
			.TotalInterfaces        = 1,

			.ConfigurationNumber    = 1,
			.ConfigurationStrIndex  = NO_DESCRIPTOR,

			.ConfigAttributes       = USB_CONFIG_ATTR_BUSPOWERED,

			.MaxPowerConsumption    = USB_CONFIG_POWER_MA(500)
		},

	.XmegaExampleInterface =
		{
			.Header                 = {.Size = sizeof(USB_Descriptor_Interface_t), .Type = DTYPE_Interface},

			.InterfaceNumber        = 0,
			.AlternateSetting       = 0,

			.TotalEndpoints         = 2,

			.Class                  = USB_CSCP_VendorSpecificClass,
			.SubClass               = 0x00,
			.Protocol               = 0x00,

			.InterfaceStrIndex      = NO_DESCRIPTOR
		},
	.Test_DataInEndpoint =
		{
			.Header                 = {.Size = sizeof(USB_Descriptor_Endpoint_t), .Type = DTYPE_Endpoint},

			.EndpointAddress        = (ENDPOINT_DESCRIPTOR_DIR_IN | 1),
			.Attributes             = (EP_TYPE_BULK | ENDPOINT_ATTR_NO_SYNC | ENDPOINT_USAGE_DATA),
			.EndpointSize           = 64,
			.PollingIntervalMS      = 0x00
		},
	.Test_DataOutEndpoint =
		{
			.Header                 = {.Size = sizeof(USB_Descriptor_Endpoint_t), .Type = DTYPE_Endpoint},

			.EndpointAddress        = (ENDPOINT_DESCRIPTOR_DIR_OUT | 2),
			.Attributes             = (EP_TYPE_BULK | ENDPOINT_ATTR_NO_SYNC | ENDPOINT_USAGE_DATA),
			.EndpointSize           = 32,
			.PollingIntervalMS      = 0x00
		},
};

/** Language descriptor structure. This descriptor, located in FLASH memory, is returned when the host requests
 *  the string descriptor with index 0 (the first index). It is actually an array of 16-bit integers, which indicate
 *  via the language ID table available at USB.org what languages the device supports for its string descriptors.
 */
const USB_Descriptor_String_t PROGMEM XmegaExample_LanguageString =
{
	.Header                 = {.Size = USB_STRING_LEN(1), .Type = DTYPE_String},

	.UnicodeString          = {LANGUAGE_ID_ENG}
};

/** Manufacturer descriptor string. This is a Unicode string containing the manufacturer's details in human readable
 *  form, and is read out upon request by the host when the appropriate string ID is requested, listed in the Device
 *  Descriptor.
 */
const USB_Descriptor_String_t PROGMEM XmegaExample_ManufacturerString =
{
	.Header                 = {.Size = USB_STRING_LEN(13), .Type = DTYPE_String},

	.UnicodeString          = L"Nonolith Labs"
};

/** Product descriptor string. This is a Unicode string containing the product's details in human readable form,
 *  and is read out upon request by the host when the appropriate string ID is requested, listed in the Device
 *  Descriptor.
 */
const USB_Descriptor_String_t PROGMEM XmegaExample_ProductString =
{
	.Header                 = {.Size = USB_STRING_LEN(8), .Type = DTYPE_String},

	.UnicodeString          = L"CEE"
};


/* WebUSB + Microsoft OS 2.0 descriptors.
 *
 * The XMEGA USB stack sends control IN data as a single packet, so every
 * descriptor here must fit in the 64-byte EP0 buffer: BOS = 57 bytes,
 * MS OS 2.0 descriptor set = 30 bytes, landing page URL = 53 bytes.
 */

#define BOS_TOTAL_LENGTH       (5 + 24 + 28)
#define MSOS20_SET_LENGTH      (10 + 20)
#define LANDING_PAGE_URL       "pixelpulseng.github.io/pixelpulse/pixelpulse.html"

const uint8_t PROGMEM CEE_BOSDescriptor[BOS_TOTAL_LENGTH] =
{
	// BOS header
	5, DTYPE_BOS, BOS_TOTAL_LENGTH & 0xFF, BOS_TOTAL_LENGTH >> 8, 2,

	// WebUSB platform capability, UUID {3408b638-09a9-47a0-8bfd-a0768815b665}
	24, 0x10 /* DEVICE CAPABILITY */, 0x05 /* PLATFORM */, 0x00,
	0x38, 0xB6, 0x08, 0x34, 0xA9, 0x09, 0xA0, 0x47,
	0x8B, 0xFD, 0xA0, 0x76, 0x88, 0x15, 0xB6, 0x65,
	0x00, 0x01,               // bcdVersion 1.00
	WEBUSB_VENDOR_CODE,       // bVendorCode
	WEBUSB_LANDING_PAGE,      // iLandingPage

	// Microsoft OS 2.0 platform capability, UUID {D8DD60DF-4589-4CC7-9CD2-659D9E648A9F}
	28, 0x10, 0x05, 0x00,
	0xDF, 0x60, 0xDD, 0xD8, 0x89, 0x45, 0xC7, 0x4C,
	0x9C, 0xD2, 0x65, 0x9D, 0x9E, 0x64, 0x8A, 0x9F,
	0x00, 0x00, 0x03, 0x06,   // dwWindowsVersion: Windows 8.1+
	MSOS20_SET_LENGTH & 0xFF, MSOS20_SET_LENGTH >> 8,
	MSOS20_VENDOR_CODE,       // bMS_VendorCode
	0x00,                     // bAltEnumCode
};

// Binds WinUSB on Windows so WebUSB/libusb work without Zadig.
const uint8_t PROGMEM CEE_MSOS20DescriptorSet[MSOS20_SET_LENGTH] =
{
	// MS_OS_20_SET_HEADER_DESCRIPTOR
	10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x06,
	MSOS20_SET_LENGTH & 0xFF, MSOS20_SET_LENGTH >> 8,
	// MS_OS_20_FEATURE_COMPATIBLE_ID: WINUSB
	20, 0x00, 0x03, 0x00,
	'W', 'I', 'N', 'U', 'S', 'B', 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0,
};

typedef struct {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bScheme;
	char    URL[sizeof(LANDING_PAGE_URL) - 1]; // not NUL-terminated
} __attribute__((packed)) WebUSB_URL_Descriptor_t;

const WebUSB_URL_Descriptor_t PROGMEM CEE_LandingPageURL =
{
	.bLength         = sizeof(WebUSB_URL_Descriptor_t),
	.bDescriptorType = 0x03, // WEBUSB_URL
	.bScheme         = 0x01, // https://
	.URL             = LANDING_PAGE_URL,
};

_Static_assert(BOS_TOTAL_LENGTH <= 64 && MSOS20_SET_LENGTH <= 64 && sizeof(CEE_LandingPageURL) <= 64,
               "EP0 replies are limited to one 64-byte packet");

uint16_t CEE_GetVendorDescriptor(uint8_t bRequest, uint16_t wValue, uint16_t wIndex, const void** const address)
{
	if (bRequest == WEBUSB_VENDOR_CODE && wIndex == 2 /* GET_URL */ && wValue == WEBUSB_LANDING_PAGE){
		*address = &CEE_LandingPageURL;
		return sizeof(CEE_LandingPageURL);
	}
	if (bRequest == MSOS20_VENDOR_CODE && wIndex == 7 /* MS_OS_20_DESCRIPTOR_INDEX */){
		*address = CEE_MSOS20DescriptorSet;
		return sizeof(CEE_MSOS20DescriptorSet);
	}
	return NO_DESCRIPTOR;
}

/** This function is called by the library when in device mode, and must be overridden (see library "USB Descriptors"
 *  documentation) by the application code so that the address and size of a requested descriptor can be given
 *  to the USB library. When the device receives a Get Descriptor request on the control endpoint, this function
 *  is called so that the descriptor details can be passed back and the appropriate descriptor sent back to the
 *  USB host.
 */
uint16_t CALLBACK_USB_GetDescriptor(const uint16_t wValue,
                                    const uint8_t wIndex,
                                    const void** const DescriptorAddress)
{
	const uint8_t  DescriptorType   = (wValue >> 8);
	const uint8_t  DescriptorNumber = (wValue & 0xFF);

	const void* Address = NULL;
	uint16_t    Size    = NO_DESCRIPTOR;

	switch (DescriptorType)
	{
		case DTYPE_Device:
			Address = &XmegaExample_DeviceDescriptor;
			Size    = sizeof(USB_Descriptor_Device_t);
			break;
		case DTYPE_Configuration:
			Address = &XmegaExample_ConfigurationDescriptor;
			Size    = sizeof(USB_Descriptor_Configuration_t);
			break;
		case DTYPE_BOS:
			Address = CEE_BOSDescriptor;
			Size    = sizeof(CEE_BOSDescriptor);
			break;
		case DTYPE_String:
			switch (DescriptorNumber)
			{
				case 0x00:
					Address = &XmegaExample_LanguageString;
					Size    = pgm_read_byte(&XmegaExample_LanguageString.Header.Size);
					break;
				case 0x01:
					Address = &XmegaExample_ManufacturerString;
					Size    = pgm_read_byte(&XmegaExample_ManufacturerString.Header.Size);
					break;
				case 0x02:
					Address = &XmegaExample_ProductString;
					Size    = pgm_read_byte(&XmegaExample_ProductString.Header.Size);
					break;
			}

			break;
	}

	*DescriptorAddress = Address;
	return Size;
}

