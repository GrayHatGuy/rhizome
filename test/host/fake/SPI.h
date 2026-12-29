#pragma once
struct FakeSpi { void begin(int, int, int, int) {} };
extern FakeSpi SPI;
typedef FakeSpi SPIClass;
