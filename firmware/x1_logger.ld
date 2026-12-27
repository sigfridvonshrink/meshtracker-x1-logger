/* Linker script to configure memory regions. */

SEARCH_DIR(.)
GROUP(-lgcc -lc -lnosys)

MEMORY
{
  /* The program's place, below the two slots for the phone's orbit files (0x84000-0xDE000, src/push.cpp). Above them,
     from 0xED000, Bluetooth's bonds in the file system Meshtastic's settings had. */
  FLASH (rx)     : ORIGIN = 0x27000, LENGTH = 0x84000 - 0x27000

  /* Below 0x20006000: the SoftDevice's, once Bluetooth starts it for the phone's push (Adafruit's own layout for S140 7). */
  RAM (rwx) :  ORIGIN = 0x20006000, LENGTH = 0x20040000 - 0x20006000
}

SECTIONS
{
  . = ALIGN(4);
  .svc_data :
  {
    PROVIDE(__start_svc_data = .);
    KEEP(*(.svc_data))
    PROVIDE(__stop_svc_data = .);
  } > RAM
  
  .fs_data :
  {
    PROVIDE(__start_fs_data = .);
    KEEP(*(.fs_data))
    PROVIDE(__stop_fs_data = .);
  } > RAM
} INSERT AFTER .data;

/* RAM that the start does not clear: the track page being built survives a restart of the controller (main.cpp). */
SECTIONS
{
  .noinit (NOLOAD) :
  {
    . = ALIGN(4);
    KEEP(*(.noinit*))
    . = ALIGN(4);
  } > RAM
} INSERT AFTER .bss;

INCLUDE "nrf52_common.ld"
