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
#include <boot/boardconfig.h>

#define FLASH_PAGE_SIZE 4096
#define FLASH_PAGE_BITS 11
#define ADDR_TAGS    TAGS_ADDR

#define SMEM_APPS_BOOT_MODE 106

#ifdef SURF7X30
#define EBI1_SIZE_195M 0xC300000
#define EBI1_SIZE_123M 0x7B00000
#define EBI1_SIZE_72M  0x4800000
#define EBI1_ADR1    PHYSICAL_DRAM_BASE
#define EBI1_ADR2    0x40000000
#endif

#ifdef SURF8K
#define EBI1_SIZE1   0x0E800000 //232MB for 256/512/1024MB RAM
#define EBI1_ADR1    PHYSICAL_DRAM_BASE
#define EBI1_ADR2    0x30000000
#define EBI1_SIZE2_512M   0x10000000 //256MB for 512MB RAM
#define EBI1_SIZE2_1G     0x30000000 //768MB for 1GB RAM
#undef ENABLE_512M_RAM
#endif

#define RECOVERY_MODE 0x77665502
#define FASTBOOT_MODE 0x77665500
#define EMMC_BOOT_IMG_HEADER_ADDR 0xFF000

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

const char *emmc_flag=" androidboot.emmc=true";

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

#ifdef USE_SMEM
    modem_build_id =
           (struct smem_build_id*)smem_get_entry( SMEM_BUILD_ID_LOCATION,
                                               &build_id_struct_len );

    if( modem_build_id && build_id_struct_len)
    {
        DISPLAY_MSG("\nMSM Id: %d\n", modem_build_id->msm_id);
        msm_version_major = (modem_build_id->msm_version >> 16 ) & 0xff;
        msm_version_minor = modem_build_id->msm_version & 0xff;
        DISPLAY_MSG("MSM Version: %d.%d\n", msm_version_major, msm_version_minor);
        DISPLAY_MSG("Modem Build Id: %s\n", modem_build_id->build_id);
    }
#endif

}

int display_initialized = 0;

void display_init( void )
{
/* Temporary disabling 7627 FFA console initialization */
#if ((!defined (FFA7627_BYPASS_CONSOLE_INIT)) && (!defined (SURF7X30_BYPASS_CONSOLE_INIT)))
    if(!display_initialized)
    {
        console_init();
        display_initialized = 1;
        cprintf("\n\nUSB FastBoot:  V%s\n", get_fastboot_version());
        cprintf("Machine ID:    %d v%d\n", linux_type, revision);
        cprintf("Build Date:    "__DATE__", "__TIME__"\n");
        print_modem_build_id();
        cprintf("Serial Number: %s\n\n", serialno[0] ? serialno : "UNKNOWN");

        flash_dump_ptn();
   }
#endif
}

int check_for_1gb(void)
{
    unsigned volatile *adr1 = (unsigned *) 0x57000000;
    unsigned volatile *adr2 = (unsigned *) 0x5F000000;
    unsigned value1 = 0x55555555;
    unsigned value2 = 0xAAAAAAAA;

    *adr1 = value1;
    *adr2 = value2;

    if((value1 == *adr1) && (value2 == *adr2))
      return 1;
    else
      return 0;
}

static int emmc_boot = 0; // Flag to check if emmc boot

static void create_atags(unsigned taddr, const char *cmdline,
                         unsigned raddr, unsigned rsize)
{
    unsigned n = 0;
    unsigned pcount;
    unsigned *tags = (unsigned *) taddr;
    unsigned ebi1_size2;

    struct smem_build_id *modem_build_id;
    unsigned int build_id_struct_len=0;
    char *build_type;
    int lpddr2 = 0;

    // ATAG_CORE
    tags[n++] = 2;
    tags[n++] = 0x54410001;

#ifdef SURF7X30
    // ATAG_MEM
    // Runtime detection of board type using build id as different hardware id 
    // is not available at this time.
    #ifdef USE_SMEM
    modem_build_id =
           (struct smem_build_id*)smem_get_entry( SMEM_BUILD_ID_LOCATION,
                                               &build_id_struct_len );
    if( modem_build_id && build_id_struct_len)
    {
        build_type  = (char *)(modem_build_id->build_id) + 8;
        if (*build_type == 'A')
        {
            lpddr2 = 1;
        }
    }
    #endif

    if (!lpddr2){
        // 198M setup
        tags[n++] = 4;
        tags[n++] = 0x54410002;
        tags[n++] = EBI1_SIZE_195M;
        tags[n++] = EBI1_ADR1;
    }else{
        // 123M + 75M setup
        tags[n++] = 4;
        tags[n++] = 0x54410002;
        tags[n++] = EBI1_SIZE_123M;
        tags[n++] = EBI1_ADR1;

        tags[n++] = 4;
        tags[n++] = 0x54410002;
        tags[n++] = EBI1_SIZE_72M;;
        tags[n++] = EBI1_ADR2;
    }

#endif

#ifdef SURF8K
    // ATAG_MEM
    tags[n++] = 4;
    tags[n++] = 0x54410002;
    tags[n++] = EBI1_SIZE1;
    tags[n++] = EBI1_ADR1;

#ifdef ENABLE_512M_RAM
    ebi1_size2 = EBI1_SIZE2_512M;
#else
    ebi1_size2 = 0x00000000;
#endif
    if(check_for_1gb())
        ebi1_size2 = EBI1_SIZE2_1G;

    if (ebi1_size2 > 0) {
        // ATAG_MEM
        tags[n++] = 4;
        tags[n++] = 0x54410002;
        tags[n++] = ebi1_size2;
        tags[n++] = EBI1_ADR2;
    }
#endif

    if(rsize) {
        // ATAG_INITRD2
        tags[n++] = 4;
        tags[n++] = 0x54420005;
        tags[n++] = raddr;
        tags[n++] = rsize;
    }
    if (!emmc_boot){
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
    }
    if(cmdline && cmdline[0]) {
        const char *src;
        char *dst;
        unsigned len = 0;
        
        dst = (char*) (tags + n + 2);
        src = cmdline;
        while((*dst++ = *src++)) len++;
        if(emmc_boot)
        {
            src = emmc_flag;
            *dst--;
            while((*dst++ = *src++)) len++;
        }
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

unsigned char raw_header[4096];
static int boot_into_recovery = 0;
static int boot_from_flash = 1;
static int stop_charging = 1;

void check_reboot_reason()
{
#ifdef USE_SMEM
    unsigned *reason = 0;
    unsigned reason_len=0;
    reason = (unsigned *)smem_get_entry( SMEM_APPS_BOOT_MODE,&reason_len);
    if( reason && reason_len){
        if (*reason == RECOVERY_MODE){
            boot_into_recovery = 1;
        }else if(*reason == FASTBOOT_MODE){
            boot_from_flash = 0;
            stop_charging   = -1;
        }
    }
#endif
}

int boot_linux_from_flash(void)
{
    boot_img_hdr *hdr = (void*) raw_header;
    unsigned n;
    ptentry *p;
    unsigned offset = 0;
    const char *cmdline;
    if (!emmc_boot){
        if (!boot_into_recovery)
        {
            if((p = flash_find_ptn("boot")) == 0) {
                DISPLAY_MSG("NO BOOT PARTITION\n");
                return -1;
            }
        }
        else
        {
            if((p = flash_find_ptn("recovery")) == 0) {
                DISPLAY_MSG("NO RECOVERY PARTITION\n");
                return -1;
            }
        }

        if(flash_read(p, offset, raw_header, FLASH_PAGE_SIZE)) {
            DISPLAY_MSG("CANNOT READ BOOT IMAGE HEADER\n");
            return -1;
        }
        offset += FLASH_PAGE_SIZE;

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
    }else{
        hdr = EMMC_BOOT_IMG_HEADER_ADDR;
        if(memcmp(hdr->magic, BOOT_MAGIC, BOOT_MAGIC_SIZE)) {
            DISPLAY_MSG("INVALID BOOT IMAGE HEADER\n");
            return -1;
        }
    }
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


void key_changed(unsigned int key, unsigned int down)
{
    if(!down) return;

    /* For SURF8K, if the STOP_BOOT key is pressed the bootloader will
     * stop and USB charging of battery will start.  If the key is pressed
     * again, bootup will resume.
     *
     * For all other targets, STOP_BOOT key will bypass normal bootup
     * and stop at the bootloader.
     */

    if(key == BOOT_KEY_STOP_BOOT) {
        if(stop_charging == 0) {
            boot_from_flash = 1;
            stop_charging   = 1;
        }
        else if(stop_charging == -1) {
            /* Temporary: intermediate state as the key can sometimes report
             *   two key down events.
             */
            stop_charging   = 0;
        }
        else {
            boot_from_flash = 0;
            stop_charging   = -1;
        }
    }
    else if (key == BOOT_KEY_CONTINUE_BOOT){
        boot_into_recovery = 1;
        stop_charging   = 1;
    }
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
    struct smem_build_id *modem_build_id;
    unsigned int build_id_struct_len=0;
    char *build_type;
#ifdef USE_SMEM
    smem_init();
#endif

#if ((defined (SURF7X2X)) && (!defined (SURF7X25)))
    /* 7x27 target requires pll enable with shared memory lock
     * This shared memory lock is not valid when calling arm11_clock_init
     * in nandwrite context.  So seperating it out here and calling it only
     * when enabling clocks in usbloader
     */
    arm11_smem_pll_enable();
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
#ifdef USE_SMEM
#ifndef SURF7X30
    smem_ptable_init();
#endif
#endif

    board_init();
#ifdef SURF7X30
#ifdef USE_SMEM
    modem_build_id =
           (struct smem_build_id*)smem_get_entry( SMEM_BUILD_ID_LOCATION,
                                               &build_id_struct_len );
    if( modem_build_id && build_id_struct_len)
    {
        build_type  = (char *)(modem_build_id->build_id) + 13;
        if (*build_type == 'S')
        {
            emmc_boot = 1;
        }
    }
#endif
#endif
    if (!emmc_boot) {
        keypad_init();
    }
    dprintf_set_putc(uart_putc);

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
    if(!emmc_boot) {
        flash_init();

        for(n = 0; n < KEYPAD_DELAY; n++) {
            boot_poll();
        }
    }
	check_reboot_reason();

#ifdef SURF8K
    if(!boot_from_flash) {

        DISPLAY_MSG("Switched to fastboot mode...\n");

        usbloader_init();
        usb_initialized = 1;

        /* scan the keyboard and detect charger and start charging */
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
                DISPLAY_MSG("Continue boot...\n");
                break;
            }
        }
        boot_from_flash = 1;
        usb_charger_reset();
    }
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
