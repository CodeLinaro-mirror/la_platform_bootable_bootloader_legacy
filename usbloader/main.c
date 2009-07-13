/*
 * Copyright (C) 2008 The Android Open Source Project
 * All rights reserved.
 * Copyright (c) 2009, Code Aurora Forum. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *  * Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *  * Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the 
 *    distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED 
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT
 * OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <boot/boot.h>
#include <boot/uart.h>
#include <boot/tags.h>
#include <boot/flash.h>
#include <boot/board.h>

#include <bootimg.h>

#define FLASH_PAGE_SIZE 2048
#define FLASH_PAGE_BITS 11

#ifdef SURF8K
#define ADDR_TAGS    0x16000100
#elif defined(SURF7X2X)
#define ADDR_TAGS    0x00200100
#else
#define ADDR_TAGS    0x10000100
#endif

void usbloader_init(void);
void usb_poll(void);
void uart_putc(unsigned);
const char *get_fastboot_version(void);

#ifdef SURF8K
int      is_usb_connect(void);
void     usb_charger_reset(void);
unsigned is_usb_charging(void);
#endif

extern unsigned linux_type;
extern unsigned linux_tags;

static unsigned revision = 0;

char serialno[32];

void dump_smem_info(void);

#define SMEM_BUILD_ID_LOCATION	137
#define SMEM_BUILD_ID_LENGTH	32

struct smem_build_id
{
    unsigned format;
    unsigned msm_id;
    unsigned msm_version;
    unsigned build_id[SMEM_BUILD_ID_LENGTH];
};


static void print_modem_build_id( void )
{
    struct smem_build_id *modem_build_id;
    unsigned int build_id_struct_len=0;
    unsigned msm_version_major = 0, msm_version_minor = 0;

    modem_build_id =
           (struct smem_build_id*)smem_get_entry( SMEM_BUILD_ID_LOCATION,
                                               &build_id_struct_len );

    if( modem_build_id && build_id_struct_len)
    {
        cprintf("MSM Id: %d\n", modem_build_id->msm_id);
        msm_version_major = (modem_build_id->msm_version >> 16 ) & 0xff;
        msm_version_minor = modem_build_id->msm_version & 0xff;
        cprintf("MSM Version: %d.%d\n", msm_version_major, msm_version_minor);
        cprintf("Modem Build Id: %s\n", modem_build_id->build_id);
    }

}

int display_initialized = 0;

void display_init( void )
{
/* Temporary disabling 7627 FFA console initialization */
#ifndef FFA7627_BYPASS_CONSOLE_INIT
    if(!display_initialized)
    {
        console_init();
        display_initialized = 1;
        cprintf("\n\nUSB FastBoot:  V%s\n", get_fastboot_version());
        cprintf("Machine ID:    %d v%d\n", linux_type, revision);
        cprintf("Build Date:    "__DATE__", "__TIME__"\n");
        print_modem_build_id();
        cprintf("Serial Number: %s\n\n", serialno[0] ? serialno : "UNKNOWN");
   }
#endif
}


static void create_atags(unsigned taddr, const char *cmdline,
                         unsigned raddr, unsigned rsize)
{
    unsigned n = 0;
    unsigned pcount;
    unsigned *tags = (unsigned *) taddr;

        // ATAG_CORE 
    tags[n++] = 2;
    tags[n++] = 0x54410001;

    if(rsize) {
        // ATAG_INITRD2
        tags[n++] = 4;
        tags[n++] = 0x54420005;
        tags[n++] = raddr;
        tags[n++] = rsize;
    }

    if((pcount = flash_get_ptn_count())){
        ptentry *ptn;
        unsigned pn;
        unsigned m = n + 2;

        for(pn = 0; pn < pcount; pn++) {
            ptn = flash_get_ptn(pn);
            memcpy(tags + m, ptn, sizeof(ptentry));
            m += (sizeof(ptentry) / sizeof(unsigned));
        }
        
        tags[n + 0] = m - n;
        tags[n + 1] = 0x4d534d70;
        n = m;
    }
    if(cmdline && cmdline[0]) {
        const char *src;
        char *dst;
        unsigned len = 0;
        
        dst = (char*) (tags + n + 2);
        src = cmdline;
        while((*dst++ = *src++)) len++;
        
        len++;
        len = (len + 3) & (~3);

            // ATAG_CMDLINE
        tags[n++] = 2 + (len / 4);
        tags[n++] = 0x54410009;

        n += (len / 4);
    }
    
        // ATAG_NONE
    tags[n++] = 0;
    tags[n++] = 0;
}

static void boot_linux(unsigned kaddr)
{
    void (*entry)(unsigned,unsigned,unsigned) = (void*) kaddr;

    entry(0, board_machtype(), ADDR_TAGS);
}

unsigned char raw_header[2048];

int boot_linux_from_flash(void)
{
    boot_img_hdr *hdr = (void*) raw_header;
    unsigned n;
    ptentry *p;
    unsigned offset = 0;
    const char *cmdline;

    if((p = flash_find_ptn("boot")) == 0) {
        DISPLAY_MSG("NO BOOT PARTITION\n");
        return -1;
    }

    if(flash_read(p, offset, raw_header, FLASH_PAGE_SIZE)) {
        DISPLAY_MSG("CANNOT READ BOOT IMAGE HEADER\n");
        return -1;
    }
    offset += 2048;
    
    if(memcmp(hdr->magic, BOOT_MAGIC, BOOT_MAGIC_SIZE)) {
        DISPLAY_MSG("INVALID BOOT IMAGE HEADER\n");
        return -1;
    }

    n = (hdr->kernel_size + (FLASH_PAGE_SIZE - 1)) & (~(FLASH_PAGE_SIZE - 1));
    if(flash_read(p, offset, (void*) hdr->kernel_addr, n)) {
        DISPLAY_MSG("CANNOT READ KERNEL IMAGE\n");
        return -1;
    }
    offset += n;

    n = (hdr->ramdisk_size + (FLASH_PAGE_SIZE - 1)) & (~(FLASH_PAGE_SIZE - 1));
    if(flash_read(p, offset, (void*) hdr->ramdisk_addr, n)) {
        DISPLAY_MSG("CANNOT READ RAMDISK IMAGE\n");
        return -1;
    }
    offset += n;
    
    dprintf("\nkernel  @ %x (%d bytes)\n", hdr->kernel_addr, hdr->kernel_size);
    dprintf("ramdisk @ %x (%d bytes)\n\n\n", hdr->ramdisk_addr, hdr->ramdisk_size);

    if(hdr->cmdline[0]) {
        cmdline = (char*) hdr->cmdline;
    } else {
        cmdline = board_cmdline();
        if(cmdline == 0) {
            cmdline = "mem=50M console=null";
        }
    }
    //DISPLAY_MSG("cmdline = '%s'\n", cmdline);
    
    //DISPLAY_MSG("\nBooting Linux\n");

    create_atags(ADDR_TAGS, cmdline,
                 hdr->ramdisk_addr, hdr->ramdisk_size);
    
    boot_linux(hdr->kernel_addr);
    return 0;
}


static void tag_dump(unsigned tag, void *data, unsigned sz, void *cookie)
{
    dprintf("tag type=%x data=%x size=%x\n", tag, (unsigned) data, sz);
}

static struct tag_handler tag_dump_handler = {
    .func = tag_dump,
    .type = 0,
};

void xdcc_putc(unsigned x)
{
    while (dcc_putc(x) < 0) ;
}

#define SERIALNO_STR "androidboot.serialno="
#define SERIALNO_LEN strlen(SERIALNO_STR)

static int boot_from_flash = 1;
static int stop_charging = 0;

void key_changed(unsigned int key, unsigned int down)
{
    if(!down) return;
    /* For SURF8K when the device is powered ON with USB connected, the
     * A11 will stop in the bootloader and start charging code. To exist from
     * the charging the stop key needs to be pressed.
     * If USB is not connected during device power ON the A11 continues with
     * booting of Android. Only when the stop key is pressed in this scenario
     * the A11 will stop in the bootloader enabling fastboot. */
#ifdef BOOTLOADER_CHARGING
#ifdef SURF8K
    if(key == BOOT_KEY_STOP_BOOT)
    {
       if(stop_charging) boot_from_flash = 0;

       stop_charging = 1;
    }
#endif  /* SURF8K */
#else
    if(key == BOOT_KEY_STOP_BOOT) boot_from_flash = 0;
#endif /* BOOTLOADER_CHARGING */
}

static int tags_okay(unsigned taddr)
{
    unsigned *tags = (unsigned*) taddr;

    if(taddr != ADDR_TAGS) return 0;
    if(tags[0] != 2) return 0;
    if(tags[1] != 0x54410001) return 0;

    return 1;
}

int _main(unsigned zero, unsigned type, unsigned tags)
{    
    const char *cmdline = 0;
    int n;
    int usb_initialized = 0;
    
#ifdef USE_SMEM 
    smem_init();
#endif

    arm11_clock_init();

        /* must do this before board_init() so that we
        ** use the partition table in the tags if it 
        ** already exists 
        */
    if((zero == 0) && (type != 0) && tags_okay(tags)) {
        linux_type = type;
        linux_tags = tags;

        cmdline = tags_get_cmdline((void*) linux_tags);
        
        tags_import_partitions((void*) linux_tags);
        revision = tags_get_revision((void*) linux_tags);
        if(revision == 1) {
            console_set_colors(0x03E0, 0xFFFF);
        }
        if(revision == 2) {
            console_set_colors(0x49B2, 0xFFFF);
        }

            /* we're running as a second-stage, so wait for interrupt */
        boot_from_flash = 0;
    } else {
        linux_type = board_machtype();
        linux_tags = 0;
    }

    board_init();
    keypad_init();
    

#ifdef BOOT_DEBUG
    dprintf_set_putc(uart_putc);
#endif
    if(linux_tags == 0) {
            /* generate atags containing partitions 
             * from the bootloader, etc 
             */
        linux_tags = ADDR_TAGS;
        create_atags(linux_tags, 0, 0, 0);
    }
    
    if (cmdline) {
        char *sn = strstr(cmdline, SERIALNO_STR);
        if (sn) {
            char *s = serialno;
            sn += SERIALNO_LEN;
            while (*sn && (*sn != ' ') && ((s - serialno) < 31)) {
                *s++ = *sn++;
            }
            *s++ = 0;
        }
    }

    usbloader_init();

    flash_dump_ptn();

    flash_init();

// keypad is scanned three times for any key pressed
        /* scan the keyboard a bit */
    for(n = 0; n < KEYPAD_DELAY; n++) {
        boot_poll();
    }

#ifdef SURF8K
    usbloader_init();
    usb_initialized = 1;

    if(is_usb_connect() && !boot_from_flash) {
        /* scan the keyboard and detect charger and start charging */
        DISPLAY_MSG("Charging...\n");
        for(;;) {
            if(is_usb_charging()) {
                /* if USB charging is in progress, pull both USB and keypad */
                boot_poll();
            } else {
                /* USB charging suspended; this is due to in-progress data transfer
                   so poll only the USB
                */
                usb_poll();
            }

            if(stop_charging == 1) {
                DISPLAY_MSG("STOP Charging...\n");
                break;
            }
        }
        boot_from_flash = 1;
    }
    usb_charger_reset();
#endif /* SURF8K */

    if (boot_from_flash) {
        //DISPLAY_MSG("\n ** BOOTING LINUX FROM FLASH **\n");
        boot_linux_from_flash();
    }


    /* initalize display */
    if (!display_initialized) {
        display_init();
    }

    if (!usb_initialized) {
        usbloader_init();
    }

    for(;;) {
        usb_poll();
    }
    return 0;
}
