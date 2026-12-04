#include "hardware/uart.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "sdcard.h"

#define BUFSIZE 100

volatile char serbuf[BUFSIZE];
volatile int seridx = 0;
volatile int newline_seen = 0;

/* Forward declarations for command handlers used in cmds[] */
void append(int argc, char *argv[]);
void cat(int argc, char *argv[]);
void cd(int argc, char *argv[]);
void date(int argc, char *argv[]);
void input(int argc, char *argv[]);
void ls(int argc, char *argv[]);
void mkdir(int argc, char *argv[]);
void mount(int argc, char *argv[]);
void pwd(int argc, char *argv[]);
void rm(int argc, char *argv[]);
void restart(int argc, char *argv[]);

void uart_rx_handler(void);

/*******************************************************************/

void init_uart(void) {
    uart_init(uart0, 115200);
    uart_set_format(uart0, 8, 1, UART_PARITY_NONE);

    gpio_set_function(0, GPIO_FUNC_UART);
    gpio_set_function(1, GPIO_FUNC_UART);
}

void init_uart_irq(void) {
    uart_set_fifo_enabled(uart0, true);

    irq_set_exclusive_handler(UART0_IRQ, uart_rx_handler);
    irq_set_enabled(UART0_IRQ, true);
    uart_set_irq_enables(uart0, true, false);
}

void uart_rx_handler(void) {
    while (uart_is_readable(uart0)) {
        char c = (char)uart_getc(uart0);

        if (c == '\r') {
            continue;
        }

        if (c == '\n') {
            uart_putc_raw(uart0, '\r');
            uart_putc_raw(uart0, '\n');
            serbuf[seridx] = '\0';
            newline_seen = 1;
            continue;
        }

        /* Hold new characters until _read() consumes the completed line */
        if (newline_seen) {
            continue;
        }

        if (c == '\b' || c == 127) {
            if (seridx > 0) {
                seridx--;
                serbuf[seridx] = '\0';
                uart_putc_raw(uart0, '\b');
                uart_putc_raw(uart0, ' ');
                uart_putc_raw(uart0, '\b');
            }
            continue;
        }

        if (c >= 32 && c <= 126 && seridx < BUFSIZE - 1) {
            serbuf[seridx++] = c;
            serbuf[seridx] = '\0';
            uart_putc_raw(uart0, c);
        }
    }
}

int _read(__unused int handle, char *buffer, int length) {
    while (!newline_seen) {
        tight_loop_contents();
    }

    int count = seridx;
    if (count + 1 > length) {
        count = length - 1;
    }

    for (int i = 0; i < count; i++) {
        buffer[i] = serbuf[i];
    }

    buffer[count] = '\n';
    count++;

    seridx = 0;
    serbuf[0] = '\0';
    newline_seen = 0;

    return count;
}

int _write(__unused int handle, char *buffer, int length) {
    for (int i = 0; i < length; i++) {
        uart_putc_raw(uart0, buffer[i]);
    }
    return length;
}

/*******************************************************************/

struct commands_t {
    const char *cmd;
    void (*fn)(int argc, char *argv[]);
};

struct commands_t cmds[] = {
    { "append",  append  },
    { "cat",     cat     },
    { "cd",      cd      },
    { "date",    date    },
    { "input",   input   },
    { "ls",      ls      },
    { "mkdir",   mkdir   },
    { "mount",   mount   },
    { "pwd",     pwd     },
    { "rm",      rm      },
    { "restart", restart }
};

void insert_echo_string(const char *str) {
    seridx = 0;
    newline_seen = 0;
    memset((void *)serbuf, 0, BUFSIZE);

    for (int i = 0; str[i] != '\0' && seridx < BUFSIZE - 1; i++) {
        char c = str[i];
        uart_write_blocking(uart0, (const uint8_t *)&c, 1);
        serbuf[seridx++] = c;
    }
    serbuf[seridx] = '\0';
}

void parse_command(char *line) {
    char *token = strtok(line, " ");
    if (token == NULL) {
        return; /* Ignore empty lines */
    }

    int argc = 0;
    char *argv[10];
    while (token != NULL && argc < 10) {
        argv[argc++] = token;
        token = strtok(NULL, " ");
    }

    size_t num_cmds = sizeof(cmds) / sizeof(cmds[0]);
    for (size_t i = 0; i < num_cmds; i++) {
        if (strcmp(cmds[i].cmd, argv[0]) == 0) {
            cmds[i].fn(argc, argv);
            return;
        }
    }

    printf("Unknown command: %s\n", argv[0]);
}

void command_shell(void) {
    char line[100];
    memset(line, 0, sizeof(line));

    setbuf(stdout, NULL);

    printf("\nEnter current ");
    insert_echo_string("date 20250701120000");
    if (fgets(line, sizeof(line), stdin) != NULL) {
        line[strcspn(line, "\r")] = '\0';
        line[strcspn(line, "\n")] = '\0';
        parse_command(line);
    }

    printf("SD Card Command Shell\r\nType 'mount' to mount the SD card.\n");
    while (1) {
        printf("\r\n> ");
        if (fgets(line, sizeof(line), stdin) != NULL) {
            line[strcspn(line, "\r")] = '\0';
            line[strcspn(line, "\n")] = '\0';
            parse_command(line);
        }
    }
}