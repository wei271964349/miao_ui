
  __local_irq_enable = ABSOLUTE(0x3f43f00);
  __local_irq_disable = ABSOLUTE(0x3f43f04);
  request_irq = ABSOLUTE(0x3f43f08);
  p33_buf = ABSOLUTE(0x3f43f0c);
  p33_xor_1byte = ABSOLUTE(0x3f43f10);
  p33_and_1byte = ABSOLUTE(0x3f43f14);
  p33_or_1byte = ABSOLUTE(0x3f43f18);
  p33_tx_1byte = ABSOLUTE(0x3f43f1c);
  p33_rx_1byte = ABSOLUTE(0x3f43f20);
  P33_CON_SET = ABSOLUTE(0x3f43f24);
  memcpy = ABSOLUTE(0x3f43f28);
  memmove = ABSOLUTE(0x3f43f2c);
  memcmp = ABSOLUTE(0x3f43f30);
  memset = ABSOLUTE(0x3f43f34);
  strcmp = ABSOLUTE(0x3f43f38);
  strlen = ABSOLUTE(0x3f43f3c);
  strchr = ABSOLUTE(0x3f43f40);
  __iumoddi3 = ABSOLUTE(0x3f43f44);
  __divdf3 = ABSOLUTE(0x3f43f48);
  ic_pll_init = ABSOLUTE(0x3f43f4c);
  sfc_suspend = ABSOLUTE(0x3f43f50);
  sfc_resume = ABSOLUTE(0x3f43f54);
  sfc_drop_cache = ABSOLUTE(0x3f43f58);
  IcuCmdKst = ABSOLUTE(0x3f43f5c);
  IcuCmdSend = ABSOLUTE(0x3f43f60);
  IcuEnable = ABSOLUTE(0x3f43f64);
  IcuDisable = ABSOLUTE(0x3f43f68);
  IcuInitial = ABSOLUTE(0x3f43f6c);
  IcuLockRegion = ABSOLUTE(0x3f43f70);
  IcuFlushinvAll = ABSOLUTE(0x3f43f74);
  chip_crc16 = ABSOLUTE(0x3f43f78);
  CrcDecode = ABSOLUTE(0x3f43f7c);
  mask_init = ABSOLUTE(0x3f43f80);
  wdt_clear = ABSOLUTE(0x3f43f84);
  nvram_set_boot_state = ABSOLUTE(0x3f43f88);
  chip_reset = ABSOLUTE(0x3f43f8c);
  flash_poweron = ABSOLUTE(0x3f43f90);
  flash_poweroff = ABSOLUTE(0x3f43f94);
  the_debug_isr = ABSOLUTE(0x3f43f98);
  doe = ABSOLUTE(0x3f43f9c);
  LZ4_setStreamDecode = ABSOLUTE(0x3f43fa0);
  LZ4_decompress_safe_continue = ABSOLUTE(0x3f43fa4);
  LZ4_decompress_generic = ABSOLUTE(0x3f43fa8);
  LZ4_decompress_safe_usingDict = ABSOLUTE(0x3f43fac);
  dec_isd_cfg_ini = ABSOLUTE(0x3f43fb0);
  msfc_norflash_init = ABSOLUTE(0x3f43fb4);
  msfc_norflash_ioctl = ABSOLUTE(0x3f43fb8);
  msfc_norflash_entry_sleep = ABSOLUTE(0x3f43fbc);
  msfc_norflash_exit_sleep = ABSOLUTE(0x3f43fc0);
  msfc_norflash_enter_4byte_addr = ABSOLUTE(0x3f43fc4);
  msfc_get_norflash_uuid = ABSOLUTE(0x3f43fc8);
  msfc_norflash_erase = ABSOLUTE(0x3f43fcc);
  msfc_norflash_write = ABSOLUTE(0x3f43fd0);
  msfc_norflash_read = ABSOLUTE(0x3f43fd4);
  cbuf_read = ABSOLUTE(0x3f43fd8);
  cbuf_write = ABSOLUTE(0x3f43fdc);
  cbuf_is_write_able = ABSOLUTE(0x3f43fe0);
  cbuf_write_alloc = ABSOLUTE(0x3f43fe4);
  cbuf_write_updata = ABSOLUTE(0x3f43fe8);
  cbuf_read_alloc = ABSOLUTE(0x3f43fec);
  cbuf_read_updata = ABSOLUTE(0x3f43ff0);
  cbuf_init = ABSOLUTE(0x3f43ff4);
  cbuf_clear = ABSOLUTE(0x3f43ff8);
  cbuf_rewrite = ABSOLUTE(0x3f43ffc);
  mask_flash_info = ABSOLUTE(0x3f09d38);
  g_boot_soft_flag = ABSOLUTE(0x3f09d00);
  efuse_page0 = ABSOLUTE(0x3f09d28);
  efuse_page1 = ABSOLUTE(0x3f09d30);
  efuse_page2 = ABSOLUTE(0x3f09d34);
  _IRQ_MEM_ADDR = ABSOLUTE(0x3f09f00);
  _RAM_LIMIT_L = ABSOLUTE(0x3f00000);
  _MASK_USED_MEM_END = ABSOLUTE(0x3f004f4);
  _MASK_EXPORT_MEM_BEGIN = ABSOLUTE(0x3f09d00);
  _MASK_EXPORT_MEM_SIZE = ABSOLUTE(0xf4);
  bit_clr_ie = ABSOLUTE(0x3f422e2);
  exception_irq_handler = ABSOLUTE(0x3f4003a);


_BOOT_RAM_BEGIN = _MASK_EXPORT_MEM_BEGIN - 0x24;
MEMORY
{
 app_code(rx) : ORIGIN = 0x4000100, LENGTH = 64M-0x100
    ram0(rw) : ORIGIN = 0x3f00000, LENGTH = _BOOT_RAM_BEGIN - 0x3f00000
    boot_ram(rw) : ORIGIN = _BOOT_RAM_BEGIN, LENGTH = 0x24
}

ENTRY(_start)

SECTIONS
{


    . = ORIGIN(boot_ram);
    .boot_data ALIGN(4):
    {
        PROVIDE(boot_data_buf_start = .);
         *(.boot_info)
        PROVIDE(boot_data_buf_end = .);
    } > boot_ram

    . = ORIGIN(ram0);
    .data ALIGN(4):
    {
        PROVIDE(data_buf_start = .);
        *(.data*)
        *(.*.data)

  cache_Lx_code_text_begin = .;
        *(.common)



        *(.*.text.cache.L1)
        *(.*.text.cache.L2)
        *(.*.text.cache.L3)
        . = (. + 3) / 4 * 4 ;
        cache_Lx_code_text_end = .;
        PROVIDE(data_buf_end = .);
 } > ram0

 .debug_data ALIGN(4):
 {
        PROVIDE(debug_buf_start = .);
        *(.debug_bss)
        *(.debug_data)
        PROVIDE(debug_buf_end = .);
    } > ram0


    .bss (NOLOAD) : SUBALIGN(4)
    {
        PROVIDE(bss_buf_start = .);
        . = ALIGN(32);
        _cpu0_sstack_begin = .;
        . = ALIGN(32);
        *(.intr_stack)
        . = ALIGN(32);
  *(.stack_magic);
        . = ALIGN(32);
        *(.stack)
        . = ALIGN(32);
  *(.stack_magic0);
        . = ALIGN(32);
        _cpu0_sstack_end = .;
        . = ALIGN(32);
  _system_data_begin = .;
        *(.bss)
        *(.*.data.bss)
     *(.non_volatile_ram)
        _system_data_end = .;
        *(.DAC_BUFFER)
        *(.AUDIO_ADC_BUFFER)
        PROVIDE(bss_buf_end = .);
    } > ram0


    .effect_buf ALIGN(4):
    {
        PROVIDE(effect_buf_start = .);
        . = ALIGN(4);
        *(.sp_data)
        . = ALIGN(4);
        *(.rs_data)


  . = ALIGN(4);
        *(.voicechanger_data);
  . = ALIGN(4);
        *(.echo_data);
  . = ALIGN(4);
        *(.vp_data);
  . = ALIGN(4);
        *(.pcm_eq_data);
        PROVIDE(effect_buf_end = .);

    } > ram0

    .dec_buf ALIGN(32):
    {
        PROVIDE(a_buf_start = .);
        *(.a_data);
        PROVIDE(a_buf_end = .);
    } > ram0

    .f_fat_data ALIGN(32):
 {
        PROVIDE(fat_buf_start = .);
        *(.fat_buf)
        . = ALIGN(4);
        *(.fat_tmp_buf);
        PROVIDE(fat_buf_end = .);
 } > ram0

    _overlay_start = .;

    OVERLAY : AT(0x200000)
    {
        .d_toy_music
        {
            PROVIDE(toy_music_buf_start = .);
            *(.toy_music_data);
            PROVIDE(toy_music_buf_end = .);
        }
        .d_midi_ctrl
        {
            PROVIDE(midi_ctrl_buf_start = .);
            *(.midi_ctrl_buf);
            PROVIDE(midi_ctrl_buf_end = .);
        }
        .d_midi
        {
            PROVIDE(midi_buf_start = .);
            *(.midi_buf);
            PROVIDE(midi_buf_end = .);
        }
        .d_ump3
        {
            . = toy_music_buf_end;
            PROVIDE(ump3_buf_start = .);
            *(.ump3_data);
            PROVIDE(ump3_buf_end = .);
        }
        .d_mp3_st
        {
            . = toy_music_buf_end;
            PROVIDE(mp3_st_buf_start = .);
            *(.mp3_st_data);
            PROVIDE(mp3_st_buf_end = .);
        }

        .d_wav
        {
            . = toy_music_buf_end;
            PROVIDE(wav_buf_start = .);
            *(.wav_data);
            PROVIDE(wav_buf_end = .);
        }
        .d_f1a
        {
            . = toy_music_buf_end;
            PROVIDE(f1a_1_buf_start = .);
            *(.f1a_1_buf);
            PROVIDE(f1a_1_buf_end = .);
           PROVIDE(f1a_2_buf_start = .);
            *(.f1a_2_buf);
           PROVIDE(f1a_2_buf_end = .);
        }
        .pc_buffer
        {
            *(.usb_msd_dma)
            *(.usb_hid_dma )
            *(.usb_config_var)
            *(.mass_storage)
            *(.usb_iso_dma)
            *(.uac_var)
            *(.uac_rx)
            pc_data_end = .;
        }
        .norflash_cache
        {
   norflash_buffer_start = MAX(mp3_st_buf_end,pc_data_end);
            . = ABSOLUTE(norflash_buffer_start);
            *(.norflash_cache_buf)
        }
        .d_rec
        {
           PROVIDE(rec_data_start = .);
            *(.rec_data)
           PROVIDE(rec_data_end = .);
        }
        .d_enc_ima
        {
            . = rec_data_end;
           PROVIDE(enc_a_data_start = .);
            *(.enc_a_data);
           PROVIDE(enc_a_data_end = .);
        }
        .d_enc_mp3
        {
            . = rec_data_end;
           PROVIDE(enc_mp3_data_start = .);
            *(.enc_mp3_data);
           PROVIDE(enc_mp3_data_end = .);
        }

    } > ram0

    _overlay_end = .;
    .heap_buf ALIGN(4):
    {
        PROVIDE(_free_start = .);
        . = LENGTH(ram0) + ORIGIN(ram0) - 1;
        PROVIDE(_free_end = .);
    } > ram0


    _ram_end = .;


    . = ORIGIN(app_code);
    .app_code ALIGN(32):
    {
        app_code_text_begin = .;
        *startup.o(.text)
        . = ALIGN(32);
        *(*.f1a_code)
  _VERSION_BEGIN = .;
        KEEP(*(.version))
  _VERSION_END = .;
        *(.debug)
        *(.debug_const)
        *(.debug_code)
        *(.debug_string)


        *(*.text.const)
        *(*.text)
  *(.app_root)
        *(.vm)
        . = ALIGN(32);
        _SPI_CODE_START = .;
        *(.spi_code)
        . = ALIGN(4);
        _SPI_CODE_END = .;
        *(.rodata*)
        *(.ins)
        app_code_text_end = .;


        . = ALIGN(4);
  loop_detect_handler_begin = .;
   KEEP(*(.loop_detect_region))
  loop_detect_handler_end = .;

        . = ALIGN(4);
        device_node_begin = .;
        PROVIDE(device_node_begin = .);



        _device_node_end = .;
        PROVIDE(device_node_end = .);

  vfs_ops_begin = .;



  vfs_ops_end = .;

  . = ALIGN(4);
     lp_target_begin = .;
     PROVIDE(lp_target_begin = .);
     KEEP(*(.lp_target))
     lp_target_end = .;
     PROVIDE(lp_target_end = .);

  hsb_critical_handler_begin = .;
  KEEP(*(.hsb_critical_txt))
  hsb_critical_handler_end = .;

  lsb_critical_handler_begin = .;
  KEEP(*(.lsb_critical_txt))
  lsb_critical_handler_end = .;

     app_size = .;


        . = ALIGN(32);
        text_end = .;
    } >app_code


    bss_begin = ADDR(.bss);
    bss_size = SIZEOF(.bss);


    bss_size1 = _system_data_end - _system_data_begin;
    bss_begin1 = _system_data_begin;

 data_addr = ADDR(.data) ;
 data_begin = text_end ;
 data_size = SIZEOF(.data) + SIZEOF(.debug_data);

    text_size = SIZEOF(.app_code);

    _sdk_text_addr = ADDR(.app_code);
    _sdk_text_size = text_size;
    _sdk_data_size = data_size;

 boot_data_buf_size = boot_data_buf_end - boot_data_buf_start;

 data_buf_size = data_buf_end - data_buf_start;

 debug_buf_size = debug_buf_end - debug_buf_start;

 bss_buf_size = bss_buf_end - bss_buf_start;

 effect_buf_size = effect_buf_end - effect_buf_start;
 a_buf_size = a_buf_end - a_buf_start;
 fat_data_size = fat_buf_end - fat_buf_start;

 toy_music_buf_size = toy_music_buf_end - toy_music_buf_start;
 midi_ctrl_buf_size = midi_ctrl_buf_end - midi_ctrl_buf_start;
 midi_buf_size = midi_buf_end - midi_buf_start;
 ump3_buf_size = ump3_buf_end - ump3_buf_start;
 mp3_st_buf_size = mp3_st_buf_end - mp3_st_buf_start;
 wav_buf_size = wav_buf_end - wav_buf_start;
 f1a_1_buf_size = f1a_1_buf_end - f1a_1_buf_start;
 f1a_2_buf_size = f1a_2_buf_end - f1a_2_buf_start;

 rec_data_size = rec_data_end - rec_data_start;
 enc_a_data_size = enc_a_data_end - enc_a_data_start;
 enc_mp3_data_size = enc_mp3_data_end - enc_mp3_data_start;

    _overlay_size = _overlay_end - _overlay_start;
 free_size = _free_end - _free_start;
}
