# Windows launcher updates

## Trying the local simulation

Extract the entire DoomSNESRecomp-UpdateDemo-Windows-x64.zip archive. Run
DoomSNESRecomp.exe and select **Update and restart**. The first launch offers
simulated v0.05. After a successful restart the launcher shows **Simulation
complete**. **Later** keeps v0.04 and leaves the update available on the next
launch. A clean extraction lets you repeat the test.

Leave the ZIP inside UpdateDemo intact. The starter checks its compiled-in
SHA-256 digest and uses the same package reader and installer as a normal
release. Both demo executables omit the release download client. They keep
launcher preferences in demo-appearance.ini inside the extracted folder.
Updating requires no ROM or account. Normal gameplay requires the player's own
supported ROM. Multiplayer still uses networking if the player chooses it.

## Normal releases

The launcher checks the public [latest release endpoint](https://docs.github.com/en/rest/releases/releases#get-the-latest-release)
on opening. **Settings** includes a saved startup check toggle and a **Check
for updates** button. Starting straight into the game skips this check until
the launcher is opened outside gameplay. Automatic network failures stay
quiet. A manual check displays the result. The launcher waits for the user to
confirm installation. It will not open an update dialog during a match, in
the lobby, or while the two local game windows are running.

For the next public release, update the root VERSION file and publish a
matching numeric stable tag, for example v0.05 for a VERSION of 0.05. Use
the runtime packaging workflow. The Windows ZIP must be named
DoomSNESRecomp-v0.05-Windows-x64.zip or DoomSNESRecomp-v0.05-Windows-x86.zip
with the same top-level directory name without the .zip extension. It must
contain a matching GUI executable, VERSION, launcher_assets including
dread.xm, and the bundled runtime assets. Keep the restart confirmation
handler in future releases. Test the final archive with the release verifier
before publishing. Changes to source, drafts, prereleases, and replacement
assets under an unchanged version do not trigger upgrades.

A normal portable install updates in place. A full XBAND development build
keeps its executable and opens the public release from a separate subdirectory
under releases. That copy has a separate working directory and can ask the
player to select the ROM. No ROM or personal files are copied to it.

## Integrity and recovery

The Windows x64 MinGW build uses [curl for Windows](https://curl.se/windows/)
with a pinned SDK archive and the Windows certificate store. The GitHub client
uses HTTPS. It sends no ROM, local file, account token, or diagnostic data.
GitHub supplies both the ZIP and its SHA-256 digest. The digest checks file
integrity, without providing an independent signature from the developer.
Release publishing permissions remain part of the trust boundary.

The installer checks the repository path, architecture, digest, lengths,
archive layout, allowed paths, file types and CRCs. It rejects links and
paths into personal settings and saves. It stages the approved files and
copies existing release files into a dated folder under Update Backups. A
copy of the current executable handles installation after the launcher
exits. It verifies the staged bytes again and replaces the executable last.
A failed replacement or an exit before the new launcher's first presentation
triggers restoration. A slow but still running launcher is left alone. For
manual recovery after an interruption, close both versions and copy the
contents of the appropriate dated backup over the game folder, excluding
any incoming directory.

## Developer verification

Run the doom_release_update CTest for offline release and ZIP regression
tests. The doom_update_verify executable accepts a GitHub release JSON file,
the installed numeric version and the Windows ZIP. It only reads data.

Build the simulation in a separate Windows x64 build directory with a Release
configuration. Set DOOM_UPDATE_DEMO to FINISH and SNESRECOMP_BUILD_VERSION to
0.05-update-simulation. Stage with scripts/stage_runtime.py using the build
directory, --platform Windows-x64, --update-demo FINISH and a fresh
--output-dir outside dist. Repeat staging with --zip to create the payload.
Compute its SHA-256 digest. Reconfigure with DOOM_UPDATE_DEMO set to START,
SNESRECOMP_BUILD_VERSION set to 0.04-update-simulation and
DOOM_UPDATE_DEMO_SHA256 set to the lowercase digest. Rebuild and stage with
--update-demo START and --payload pointing at the ZIP. Repeat with --zip.
Keep these files local. Normal release builds leave both demo settings empty.

