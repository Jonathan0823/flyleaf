- **Design:** reading and the offline core come first. Reuse CrossPoint and
  FreeInk SDK features, isolate custom code and keep reader edits small.
- **Code:** check the relevant `.agents/rules/` file. Put large buffers in PSRAM,
  handle allocation failure and never run Wi-Fi and BLE together.
