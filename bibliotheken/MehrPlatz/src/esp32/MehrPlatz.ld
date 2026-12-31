/* Linker-Skript, Erklaerung in ../MehrPlatz.h

   Die Zeit- und Dateifunktionen der C-Bibliothek und der Treiber fuer LED-Ketten liegen sonst im IRAM.
   Das muessen nur Funktionen, die laufen, waehrend der Flash gerade beschrieben wird. Diese hier gehoeren nicht
   dazu, ESP-IDF kennt dafuer eigene Schalter (CONFIG_SPIRAM_CACHE_LIBTIME_IN_IRAM, CONFIG_SPIRAM_CACHE_LIBFILE_IN_IRAM,
   CONFIG_RMT_TX_ISR_HANDLER_IN_IRAM und CONFIG_RMT_ENCODER_FUNC_IN_IRAM). Speicher- und Textfunktionen wie memcpy bleiben, wo sie sind.

   Ein mit INSERT eingefuegter Abschnitt bekommt seine Funktionen vor allen anderen, also auch vor dem IRAM-Teil von
   ESP-IDF. Er muss direkt vor .flash.text stehen, denn esptool nimmt nur einen zusammenhaengenden Block Programm an. */
SECTIONS
{
  .flash.mehrplatz :
  {
    *libc.a:libc_a-asctime*.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-ctime*.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-gettzinfo.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-gmtime*.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-lcltime*.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-mktime.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-month_lengths.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-strftime.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-strptime.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-timelocal.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-tzcalc_limits.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-tzset*.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-fclose.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-fflush.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-findfp.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-fputs.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-fvwrite.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-fwrite.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-makebuf.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-refill.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-ungetc.*(.literal .literal.* .text .text.*)
    *libc.a:libc_a-wsetup.*(.literal .literal.* .text .text.*)
    *libesp_driver_rmt.a:*(.literal .literal.* .text .text.*)
    . = ALIGN(16);
  } > iram0_2_seg
}
INSERT BEFORE .flash.text;
