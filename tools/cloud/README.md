# Building in a Claude Code cloud session

Cloud sessions reach the internet through a proxy that presents its own certificate authority.
Most tools are pre-configured for it. The pioarduino PlatformIO platform is not: during a build it
points its downloads at the certificate bundle inside its private Python environment
(`~/.platformio/penv`), which does not contain the proxy CA. Toolchain downloads then fail with
`CERTIFICATE_VERIFY_FAILED`.

`tools/cloud/pio_trust_proxy.sh` appends the session's proxy CA to that bundle. It only adds trust
for the session's own proxy; it does not disable certificate verification.

Usage, from the repository root:

```bash
pio run -e esp32-s3-n4r8 || { tools/cloud/pio_trust_proxy.sh && pio run -e esp32-s3-n4r8; }
```

The first attempt creates the Python environment; the script patches it; the second attempt
builds. On a normal local machine the script is not needed and does nothing.
