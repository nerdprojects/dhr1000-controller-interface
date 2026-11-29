# DHR-1000 Controller Interface
<img src="https://raw.githubusercontent.com/nerdprojects/dhr1000-controller-interface/main/dhr1000-with-sdrpp.jpg">
This is an Arduino sketch to connect the Controller of the Sony DHR-1000 over Serial to a PC.

I use it for controlling SDR++ with it.

The Arduino sketch polls the DHR-1000 controller over SPI every 10 millisecond.
When there is a button or knob change, the binary based information is translated to human readable names and is reported over the Arduino Serial interface.

To turn LEDs on or off, the according LED name can be send over Serial to the Arduino, which then translates it to binary format and sends it to the DHR-1000 controller.

For wiring, led commands and SPI message details take a look at the sketch.

The DHR-1000 controller uses a Sony CXP80116 microcontroller that is connected through SPI over a 74HC08A AND gate used as buffer.
