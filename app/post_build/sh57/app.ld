
  local_irq_enable = ABSOLUTE(0x3f42b0c);
  local_irq_disable = ABSOLUTE(0x3f42b10);
  HWI_Install = ABSOLUTE(0x3f42b14);
  bit_set_swi = ABSOLUTE(0x3f42b18);
  bit_clr_swi = ABSOLUTE(0x3f42b1c);
  _MASK_OS_ENTER_CRITICAL = ABSOLUTE(0x3f42b20);
  _MASK_OS_EXIT_CRITICAL = ABSOLUTE(0x3f42b24);
  p33_buf = ABSOLUTE(0x3f42b28);
  p33_xor_1byte = ABSOLUTE(0x3f42b2c);
  p33_and_1byte = ABSOLUTE(0x3f42b30);
  p33_or_1byte = ABSOLUTE(0x3f42b34);
  p33_tx_1byte = ABSOLUTE(0x3f42b38);
  p33_rx_1byte = ABSOLUTE(0x3f42b3c);
  P33_CON_SET = ABSOLUTE(0x3f42b40);
  memmem = ABSOLUTE(0x3f42b44);
  memcpy = ABSOLUTE(0x3f42b48);
  memmove = ABSOLUTE(0x3f42b4c);
  memcmp = ABSOLUTE(0x3f42b50);
  memset = ABSOLUTE(0x3f42b54);
  strcmp = ABSOLUTE(0x3f42b58);
  cbuf_read = ABSOLUTE(0x3f42b5c);
  cbuf_write = ABSOLUTE(0x3f42b60);
  cbuf_is_write_able = ABSOLUTE(0x3f42b64);
  cbuf_write_alloc = ABSOLUTE(0x3f42b68);
  cbuf_write_updata = ABSOLUTE(0x3f42b6c);
  cbuf_read_alloc = ABSOLUTE(0x3f42b70);
  cbuf_read_updata = ABSOLUTE(0x3f42b74);
  cbuf_init = ABSOLUTE(0x3f42b78);
  cbuf_clear = ABSOLUTE(0x3f42b7c);
  cbuf_rewrite = ABSOLUTE(0x3f42b80);
  tab_read = ABSOLUTE(0x3f42b84);
  sys_clock_init = ABSOLUTE(0x3f42b88);
  sfc_suspend = ABSOLUTE(0x3f42b8c);
  sfc_resume = ABSOLUTE(0x3f42b90);
  sfc_drop_cache = ABSOLUTE(0x3f42b94);
  IcuInitial = ABSOLUTE(0x3f42b98);
  chip_crc16 = ABSOLUTE(0x3f42b9c);
  CrcDecode = ABSOLUTE(0x3f42ba0);
  mask_init = ABSOLUTE(0x3f42ba4);
  wdt_clear = ABSOLUTE(0x3f42ba8);
  nvram_set_boot_state = ABSOLUTE(0x3f42bac);
  chip_reset = ABSOLUTE(0x3f42bb0);
  flash_poweron = ABSOLUTE(0x3f42bb4);
  doe = ABSOLUTE(0x3f42bb8);
  LZ4_setStreamDecode = ABSOLUTE(0x3f42bbc);
  LZ4_decompress_safe_continue = ABSOLUTE(0x3f42bc0);
  LZ4_decompress_generic = ABSOLUTE(0x3f42bc4);
  LZ4_decompress_safe_usingDict = ABSOLUTE(0x3f42bc8);
  delay = ABSOLUTE(0x3f42bcc);
  uart_set_dma_dir = ABSOLUTE(0x3f42bd0);
  uart_tx_data = ABSOLUTE(0x3f42bd4);
  vm_isr_response_list_register = ABSOLUTE(0x3f42bd8);
  norflash_init = ABSOLUTE(0x3f42bdc);
  norflash_ioctl = ABSOLUTE(0x3f42be0);
  norflash_entry_sleep = ABSOLUTE(0x3f42be4);
  norflash_exit_sleep = ABSOLUTE(0x3f42be8);
  norflash_enter_4byte_addr = ABSOLUTE(0x3f42bec);
  get_norflash_uuid = ABSOLUTE(0x3f42bf0);
  norflash_erase = ABSOLUTE(0x3f42bf4);
  norflash_write = ABSOLUTE(0x3f42bf8);
  norflash_read = ABSOLUTE(0x3f42bfc);
  f1a_cos_maskrom_tab = ABSOLUTE(0x3f4004c);
  _IRQ_MEM_ADDR = ABSOLUTE(0x3f04780);
  _RAM_LIMIT_L = ABSOLUTE(0x3f00000);
  _MASK_USED_MEM_END = ABSOLUTE(0x3f00240);
  _MASK_EXPORT_MEM_BEGIN = ABSOLUTE(0x3f046c0);
  _MASK_EXPORT_MEM_SIZE = ABSOLUTE(0xb0);
  mdelay = ABSOLUTE(0x3f40f42);
  udelay = ABSOLUTE(0x3f412e4);
  exception_irq_handler = ABSOLUTE(0x3f4003a);
  spi_cs = ABSOLUTE(0x3f40760);
  spi_writebyte = ABSOLUTE(0x3f4078e);
  spi_readbyte = ABSOLUTE(0x3f4082c);
  norflash_write_enable = ABSOLUTE(0x3f407f2);
  norflash_wait_ok = ABSOLUTE(0x3f40856);
  enter_spi_code = ABSOLUTE(0x3f407da);
  exit_spi_code = ABSOLUTE(0x3f4088e);
  sfc_suspend = ABSOLUTE(0x3f40dc2);
  sfc_resume = ABSOLUTE(0x3f40df4);
  mask_flash_info = ABSOLUTE(0x3f04724);
  bit_clr_ie = ABSOLUTE(0x3f41e3c);
  ic_pll_init = ABSOLUTE(0x3f41c22);


_BOOT_RAM_BEGIN = _MASK_EXPORT_MEM_BEGIN - 0x24;
MEMORY
{
 app_code(rx) : ORIGIN = 0x4000100, LENGTH = 64M-0x100
    ram0(rw) : ORIGIN = 0x3f01000, LENGTH = _BOOT_RAM_BEGIN - 0x3f01000
    boot_ram(rw) : ORIGIN = _BOOT_RAM_BEGIN, LENGTH = 0x24
}

ENTRY(_start)

SECTIONS
{


    . = ORIGIN(boot_ram);
    .boot_data ALIGN(4):
    {
         *(.boot_info)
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
 } > ram0

    .lowpower_overlay ALIGN(4):
    {
        power_driver_data_start = .;
        *(.power_driver.data.overlay)
        *(.power_driver.text.cache.L1.overlay)
        *(.power_driver.data.bss.overlay)
        power_driver_data_end = .;
    } > ram0

 cache_Lx_code_text_end = .;

 .debug_data ALIGN(4):
 {
        PROVIDE(debug_buf_start = .);
        *(.debug_bss)
        *(.debug_data)
    } > ram0


    .bss (NOLOAD) : SUBALIGN(4)
    {
        PROVIDE(bss_buf_start = .);
        . = ALIGN(4);
        _cpu0_sstack_begin = .;
        . = ALIGN(4);
        *(.intr_stack)
        . = ALIGN(4);
  *(.stack_magic);
        . = ALIGN(4);
        *(.stack)
        . = ALIGN(4);
  *(.stack_magic0);
        . = ALIGN(4);
        _cpu0_sstack_end = .;
        . = ALIGN(4);
  _system_data_begin = .;
        *(.bss)
        *(.*.data.bss)
     *(.non_volatile_ram)
        . = ALIGN(4);
        _system_data_end = .;
        *(.DAC_BUFFER)
        *(.AUDIO_ADC_BUFFER)
    } > ram0



    .effect_buf ALIGN(4):
    {
        PROVIDE(effect_buf_start = .);
        . = ALIGN(4);
        *(.sp_data)
        . = ALIGN(4);
        *(.rs_data)


    } > ram0

    .dec_buf ALIGN(4):
    {
        PROVIDE(a_buf_start = .);
        *(.a_data);
        PROVIDE(a_buf_end = .);
    } > ram0

    _overlay_start = .;

    OVERLAY : AT(0x200000)
    {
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
        .d_toy_music
        {
            PROVIDE(toy_music_buf_start = .);
            *(.toy_music_data);
            PROVIDE(toy_music_buf_end = .);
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
        .d_rec
        {
            *(.rec_data)
            rec_data_end = .;
        }
        .d_enc_ima
        {
            . = rec_data_end;
            *(.enc_a_data)
        }
        .d_enc_mp3
        {
            . = rec_data_end;
            *(.enc_mp3_data)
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
    .app_code ALIGN(4):
    {
        app_code_text_begin = .;
        *startup.o(.text)
        . = ALIGN(4);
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
        . = ALIGN(4);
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


     app_size = .;


        . = ALIGN(4);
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

    _sdk_overlay_size = _overlay_end - _overlay_start;
    _sdk_heap_size = _free_end - _free_start;
}


lowpower_overlay_addr = power_driver_data_start;
lowpower_overlay_begin = data_begin + data_size;
lowpower_overlay_size = power_driver_data_end - power_driver_data_start;
