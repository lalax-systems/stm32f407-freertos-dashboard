#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* Network configuration (static IP; works with a direct PC link or a
 * 192.168.1.0/24 LAN such as a typical home router). */
#define APP_MAC_ADDR0   0x02
#define APP_MAC_ADDR1   0x00
#define APP_MAC_ADDR2   0x00
#define APP_MAC_ADDR3   0x12
#define APP_MAC_ADDR4   0x34
#define APP_MAC_ADDR5   0x56

#define APP_IP_ADDR0    192
#define APP_IP_ADDR1    168
#define APP_IP_ADDR2    1
#define APP_IP_ADDR3    177

#define APP_NETMASK_ADDR0   255
#define APP_NETMASK_ADDR1   255
#define APP_NETMASK_ADDR2   255
#define APP_NETMASK_ADDR3   0

#define APP_GW_ADDR0    192
#define APP_GW_ADDR1    168
#define APP_GW_ADDR2    1
#define APP_GW_ADDR3    1

#define APP_HTTP_PORT   80

/* LAN8720A PHY address (PHYAD0 strapped high on the common 2x6 module). */
#define APP_PHY_ADDRESS 0x01U

/* On-board LED D2 on PA6, active low (TIM3_CH1 PWM). */
#define APP_LED_PORT    GPIOA
#define APP_LED_PIN     GPIO_PIN_6

#endif /* APP_CONFIG_H */
