# Pluggable discovery and monitor for Arduino IDE for integration with minichlink from ch32fun

This is an implementations of pluggable-discovery and pluggable-monitor API the description of whic can be found here: https://arduino.github.io/arduino-cli/1.2/pluggable-discovery-specification/.

## Pluggable discovery 

Provides detection of connected boards/programmers and populates port menu of Arduino IDE with found items.

In this case ``fundiscovery`` utility detects any programmer supported by minichlink using libusb library and filtering by VID/PID of a USB device. Then it describes them as a port of ``minichlink`` protocol to Arduino.

## Pluggable monoitor

Allows to implement *serial monitor* substitution to communicate via custom protocol or app that does not support UART (Serial).

``funmonitor`` utility uses a *port* provided by ``fundiscovery`` to launch ``minichlink`` with specific programmer option (``-C linke`` for example) and then pipes in and out to a TCP socket provided by Arduino IDE. The output appears in the standard window of the Serial Monitor in the IDE.

## Integration

To use this utilities with Arduino IDE you need to modify a ``platform.txt`` of an arduino core of your choice with the following lines:

```
tools.minichlink.path={runtime.tools.minichlink-2982dfd-1.0.0.path}/

discovery.UIAP.pattern={runtime.tools.funfun-1.0.0.path}/fundiscovery
pluggable_discovery.UIAP.pattern="{runtime.tools.funfun-1.0.0.path}/fundiscovery"
pluggable_monitor.pattern.minichlink="{runtime.tools.funfun-1.0.0.path}/funmonitor" -m {tools.minichlink.path}{tools.minichlink.cmd}
```

This ^ example taken from UIAP Arduino core.

## Building

You need libusb (1.0.30 version for Windows) and mingw64 for windows build. Do ``make`` or ``make *specific_target*`` to build.
