#ifndef X2_WIN_PATH_H
#define X2_WIN_PATH_H

/* Windows-to-host path and file-open policy is owned by win_path.cpp. Native
   bridges use this interface instead of growing their own drive-letter rules.
 */
/* The host path of a file the guest reads, or "", which no host call opens,
   for a path that is no file of the game's (guest_path.h). */
const char *win_path(const char *input);
/* The same for a file or folder it writes, makes or removes: "" outside its own
   save folder. The install is only read. */
const char *win_path_to_write(const char *input);
const char *k32_open_path(const char *guest_path, int for_write);
int k32_open_replaced(const char *guest_path, int for_write);
void k32_open_note(const char *guest_path, int ok, int replaced,
                   const char *host_path);
void k32_file_trace(const char *operation, const char *guest_path,
                    const char *host_path, const char *outcome);
int k32_file_gate_open(void);
/* The guest path of the last map scene (Maps/...igb) the game opened, or ""
   before the first: where the player is, for a bug report. */
const char *k32_last_map_opened(void);
/* The port's derived files (derived_menus.hpp), after X2_ASSETS: the
   host path to open instead of the install's file, or NULL. */
typedef const char *(*K32AssetDeriver)(const char *guest_path);
void k32_set_asset_deriver(K32AssetDeriver deriver);
/* A second overlay root, after X2_ASSETS, for files the port writes while it
   runs (control-channel scripts). */
void k32_set_generated_assets(const char *root);
void k32_asset_report(void);

#endif
