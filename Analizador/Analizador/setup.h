// User_Setup.h — configuracion para ILI9341 2.2" SPI con ESP32
// Pines: MOSI=23, SCK=18, CS=5, DC=2, RST=4

#define USER_SETUP_LOADED

// Driver del controlador
#define ILI9341_DRIVER

// Resolucion
#define TFT_WIDTH  240
#define TFT_HEIGHT 320

// Pines SPI (bus VSPI del ESP32)
#define TFT_MOSI 23
#define TFT_MISO 19
#define TFT_SCLK 18
#define TFT_CS   5
#define TFT_DC   27
#define TFT_RST  4
// #define TFT_BL   -1   // si usas backlight por GPIO, descomenta y pon el pin

// Frecuencia SPI (8 MHz es conservador; podes subir a 27 o 40 si la pantalla lo aguanta)
#define SPI_FREQUENCY   8000000
#define SPI_READ_FREQUENCY 20000000

// Fuentes incluidas
#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF

#define SMOOTH_FONT