# getkeyandplaysound
This repository was developed for make your keyboard sensual and enjoyable.
## Discription
(Note; This only works on Windows)  
This release contains the executable file "ahegao.exe", "makeprofile.html", and a folder called "profiles".  
If you want to add a new voice, create a profile using "makeprofile.html" or make the changes directly in the profile.
## How to use
1. Dounload "release.zip" and unzip the file.
2. Do the "ahegao.exe" in the "release".
3. Console will ask you which profiles you want to use,and let the profilename in profiles at console to use the profile.  
If you want to add a new profile, you can make a new profile as zipped file with using "makeprofile.html".
Please open "makeprofile.html" on chromium browser and double click key and select a wav format file, this file will  be registered in this key.
Give the profile a name and save it as a .zip file.
Unzip the saved zip file to "profiles".

## Linux
Run the setup script:
```sh
chmod +x initialize.sh
./initialize.sh
./ahegao-linux
```
`initialize.sh` adds your user to the `input` group, grants temporary access to `/dev/input/event*`, and builds the executable. Log out and back in after setup so the group change applies to your session.
The Linux build reads profiles from `profiles/` or `ahegao/toplayvoice/profiles/`, listens to `/dev/input/event*`, and plays sounds with `paplay`, `pw-play`, or `aplay`.

To create a Linux release archive, run:
```sh
make release
```
This creates `release.tar.gz` with the executable, setup/build files, profiles, and profile editor under a `release/` directory.
## Acknowledgements
This project uses the nlohmann/json liblary by Niels Lohmann.  
Special thanks to the contributors of the project.  
Repository: [https://github.com/nlohmann/json.git](https://github.com/nlohmann/json.git)
