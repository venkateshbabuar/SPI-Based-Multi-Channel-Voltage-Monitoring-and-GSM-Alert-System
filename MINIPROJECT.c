#include <lpc21xx.h>

#define LCD_D (0xF << 10)   // D4–D7 -> P0.10–P0.13
#define RS    (1 << 8)      // RS   -> P0.8
#define E     (1 << 9)      // E    -> P0.9

#define CS    (1 << 7)      // MCP3204 CS -> P0.7


void delay(int);
void lcd_init(void);
void lcd_cmd(unsigned char);
void lcd_data(unsigned char);
void lcd_string(unsigned char *);
void lcd_integer(int);
void lcd_float(float);

void uart_init(void);
void uart_tx(unsigned char);
void uart_string(const char *);
void uart_integer(int);
void uart_float(float);

void spi_init(void);
unsigned char spi_data(unsigned char);
float read_adc(unsigned char);


void delay(int ms) {
    T0PR = 15000 - 1;
    T0TCR = 0x01;
    while (T0TC < ms);
    T0TCR = 0x03;
    T0TCR = 0x00;
}

void lcd_pulse(void) {
    IOSET0 = E;
    delay(2);
    IOCLR0 = E;
}

void lcd_send4bit(unsigned char data) {
    IOCLR0 = LCD_D;
    IOSET0 = (data & 0x0F) << 10;
    lcd_pulse();
}

void lcd_init(void) {
    IODIR0 |= LCD_D | RS | E;
    delay(20);

    lcd_cmd(0x02);   
    lcd_cmd(0x28);   
    lcd_cmd(0x0C);   
    lcd_cmd(0x06);   
    lcd_cmd(0x01);   
    delay(2);
}

void lcd_cmd(unsigned char cmd) {
    IOCLR0 = RS;
    lcd_send4bit(cmd >> 4);
    lcd_send4bit(cmd & 0x0F);
    delay(2);
}

void lcd_data(unsigned char data) {
    IOSET0 = RS;
    lcd_send4bit(data >> 4);
    lcd_send4bit(data & 0x0F);
    delay(2);
}

void lcd_string(unsigned char *p) {
    while (*p) lcd_data(*p++);
}

void lcd_integer(int n) {
    unsigned char a[5];
    signed char i = 0;
    if (n == 0) { lcd_data('0'); return; }

    if (n < 0) { lcd_data('-'); n = -n; }

    while (n > 0) { a[i++] = n % 10; n /= 10; }

    while (--i >= 0)
        lcd_data(a[i] + '0');
}

void lcd_float(float v) {
    int ip = v;
    int fp = (v - ip) * 100;
    if (fp < 0) fp = -fp;

    lcd_integer(ip);
    lcd_data('.');
    if (fp < 10) lcd_data('0');
    lcd_integer(fp);
}


void uart_init(void) {
    PINSEL0 = 0x05;
    U0LCR = 0x83;
    U0DLL = 97;
    U0DLM = 0;
    U0LCR = 0x03;
}

void uart_tx(unsigned char tx) {
    while (((U0LSR >> 5) & 1) == 0);
    U0THR = tx;
}

void uart_string(const char *s) {
    while (*s) uart_tx(*s++);
}

void uart_integer(int n) {
    char a[10];
    char i = 0;

    if (n == 0) { uart_tx('0'); return; }

    while (n > 0) {
        a[i++] = (n % 10) + '0';
        n /= 10;
    }
    while (--i >= 0)
        uart_tx(a[i]);
}

void uart_float(float v) {
    int ip = v;
    int fp = (v - ip) * 100;
    if (fp < 0) fp = -fp;

    uart_integer(ip);
    uart_tx('.');
    if (fp < 10) uart_tx('0');
    uart_integer(fp);
}


void spi_init(void) {
    PINSEL0 |= (1 << 8) | (1 << 10) | (1 << 12);  // SCK, MISO, MOSI
    IODIR0 |= CS;
    IOSET0 = CS;

    S0SPCCR = 150;
    S0SPCR = (1 << 5) | (3 << 3);     // MSTR + CPOL=1 CPHA=1
}

unsigned char spi_data(unsigned char dat) {
    S0SPDR = dat;
    while (((S0SPSR >> 7) & 1) == 0);
    return S0SPDR;
}


float read_adc(unsigned char ch) {
    unsigned char hbyte, lbyte;
    unsigned int adc_val;

    IOCLR0 = CS;

    spi_data(0x06 | ((ch & 0x04) >> 2));      // Start bit + SGL + D2
    hbyte = spi_data((ch & 0x03) << 6);       // D1, D0
    lbyte = spi_data(0x00);                   // Read LSB

    IOSET0 = CS;

    adc_val = ((hbyte & 0x0F) << 8) | lbyte;  // 12-bit result

    return (adc_val * 3.3) / 4096;
}


int main() {
    float v;
    unsigned char ch;
    int sms_count = 0;

    uart_init();
    lcd_init();
    spi_init();

    lcd_cmd(0x80);
    lcd_string("ADC Voltage 0-3");
    delay(1000);
    lcd_cmd(0x01);

    while (1) {

        for (ch = 0; ch < 4; ch++) {

            v = read_adc(ch);

            if (ch == 0) lcd_cmd(0x80);
            else if (ch == 1) lcd_cmd(0xC0);
            else if (ch == 2) lcd_cmd(0x94);
            else lcd_cmd(0xD4);

            lcd_string("CH");
            lcd_data(ch + '0');
            lcd_data('=');
            lcd_float(v);

            if (v < 2.0 && sms_count < 2) {

                uart_string("AT\r\n");
                delay(500);

                uart_string("AT+CMGF=1\r\n");
                delay(500);

                uart_string("AT+CMGS=\"+916369910072\"\r\n");
                delay(1000);

                uart_string("LOW VOLTAGE CH ");
                uart_tx(ch + '0');
                uart_tx(' ');
                uart_float(v);

                uart_tx(0x1A);     
                delay(1000);

                sms_count++;
            }
        }
    }
}
