# W1 fix progress (G-R, cycle 20)

Base: d895a49. Scope: lib/wifi_link/* (src/* only if needed).

| Finding | State |
|---|---|
| F1 | open |
| F3/F6/F7 | open |
| F5 | open |
| F8 | open |
| F9 | open |
| S1 | open |
| S2 | open |
| S3 | open |
| S4 | open |

Log:
- started; reading framework sources
- code written for F1, F3/F6/F7, F5, F8, F9, S1-S4 in lib/wifi_link (wifi_link.cpp, wifi_creds.{h,cpp}); no src/ change
- build copy: /home/mfares/.cache/sg-c20/w1fix (HEAD + lib/wifi_link only; other agents' files reset to HEAD)
- loop D PASS in copy (image 1,671,760, ram 77,704, warnings 0); ISR.3 onAlarm 403754d0 0x7a, ISR.4 .iram0.text 83,071, ISR.1/2 count=0
- W.1-W.4, W.9-W.13 run on the fixed tree: all at expected values
- SIZE vs c20-base: image_delta 35,808, ram_delta 3,096 (over the W1 row limits); building unchanged HEAD in the copy to separate the fix's share
- unchanged HEAD built in the same copy: image_delta 32,752, ram_delta 2,992 (RAM already above the 2,856 W limit at HEAD)
- fixed tree, final build: loop D PASS, image_delta 35,808 (+3,056 over HEAD; W hard limit 32,768 exceeded by 3,040), ram_delta 3,096 (+104 over HEAD); warnings 0
- ISR.1/2 count=0, ISR.3 onAlarm 403754d0 size 0x7a, ISR.4 .iram0.text 83,071: unchanged
- state: all findings fixed in code; SIZE needs an architect ruling (budget), nothing loosened; hardware rows deferred

| Finding | State |
|---|---|
| F1, F3/F6/F7, F5, F8, F9, S1, S2, S3 | fixed in code, built |
| S4 | SoftAP-off part fixed; last_err=Storage needs a contract channel (reported) |
