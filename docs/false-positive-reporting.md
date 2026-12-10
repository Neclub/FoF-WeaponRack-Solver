# False-positive reporting checklist

Use this after each release if antivirus products flag `FoF_WeaponRack_Solver.exe`. The app is unsigned open-source software; some engines treat log monitoring, clipboard copy, and the GitHub update check as suspicious. Reporting helps vendors whitelist the exact file hash.

## Before you submit

1. Build or download the release binary you want cleared.
2. Confirm the SHA-256 hash (PowerShell):

   ```powershell
   Get-FileHash -Algorithm SHA256 .\FoF_WeaponRack_Solver.exe
   ```

3. Note the version from the file properties (Details tab) or the window title.
4. Keep a short description ready, for example:

   > FoF Weapon Rack Solver is an open-source EverQuest raid helper. Source: https://github.com/Neclub/FoF-WeaponRack-Solver. It reads the EQ chat log when enabled, copies paste codes to the clipboard, and optionally checks GitHub for updates or posts to a user-configured Discord webhook. It is not malware.

## Where to report

| Vendor | Portal |
| --- | --- |
| Microsoft Defender / SmartScreen | https://www.microsoft.com/en-us/wdsi/filesubmission |
| VirusTotal community | Open the file report and mark detections as false positive if you have an account |
| Avast / AVG | https://www.avast.com/false-positive-file-form.php |
| Malwarebytes | https://www.malwarebytes.com/fp-submit |
| ESET | https://support.eset.com/en/kb141-submit-a-suspicious-file-or-website-for-analysis-virus |
| Kaspersky | https://opentip.kaspersky.com/ (upload + request reclassification if offered) |
| Bitdefender | https://www.bitdefender.com/consumer/support/answer/29358/ |

Submit only to vendors that actually flagged the build. Microsoft is the highest priority for Windows users.

## What to attach

- The exact EXE (or its SHA-256 if the portal accepts hashes)
- Project URL: https://github.com/Neclub/FoF-WeaponRack-Solver
- Release URL for that version
- Brief feature list (log monitor, clipboard, GitHub update check, optional Discord webhook)

## After vendors respond

Reputation can take days to propagate. A new build creates a new hash, so report again for each release if detections return.
