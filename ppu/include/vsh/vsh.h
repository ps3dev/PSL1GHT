/*! \file vsh/vsh.h
 \brief Functions the XMB (VSH) exports to plugins: notifications, what is
 running, and the XMB's own plugins.

 For VSH plugins: modules HEN or a CFW loader loads into the XMB process.
 Link with -lvsh (see templates/vsh-plugin).  These calls exist only inside
 the XMB; a program that calls them is refused or crashes.

 NIDs are computed from Sony's names where known (paf::View::Find,
 paf::View::GetInterface, paf::View::GetTexture, vsh::GetCooperationMode);
 the notification and the game process id are known only by NID (from
 ArtemisPS3, MIT, https://github.com/Dnawrkshp/ArtemisPS3, matching
 psdevwiki's VSH Exports page), and the notification with an icon from
 VirtualShell_PS3 (MIT, https://github.com/TheRouletteBoi/VirtualShell_PS3).
 See ppu/sprx/libvsh for the lists and sources.

 Handles and pointers the XMB returns are 32-bit addresses, returned as u32.
*/

#ifndef __VSH_VSH_H__
#define __VSH_VSH_H__

#include <ppu-types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*! \brief Show a notification in the XMB.
 \param zero Always 0.
 \param text The message (UTF-8).  */
s32 vshtask_notify(s32 zero, const char *text);

/*! \brief Show a notification in the XMB. */
#define vshNotify(text) vshtask_notify(0, (text))

/*! \brief What the console is running (vshmain_get_running_mode). */
#define VSH_RUNNING_XMB         0
#define VSH_RUNNING_GAME        1
#define VSH_RUNNING_VIDEO       2   /*!< the BD/DVD video player */
#define VSH_RUNNING_EMULATOR    3   /*!< PS1 or PSP emulation */

/*! \brief What the console is running: one of the VSH_RUNNING_ values
 (vsh::GetCooperationMode). */
u32 vshmain_get_running_mode(void);

/*! \brief The process id of the running game (when the mode is VSH_RUNNING_GAME). */
u32 vshmain_get_game_process_id(void);

/*! \brief paf::View::Find: the loaded XMB plugin (view) called \p name, for
 example "system_plugin", or 0 when it is not loaded. */
u32 paf_view_find(const char *name);

/*! \brief The function table (interface) \p id of the XMB plugin \p plugin
 (a handle from paf_view_find), as an address, or 0
 (paf::View::GetInterface(int) const, with \p plugin as the view). */
u32 paf_plugin_get_interface(u32 plugin, u32 id);

/*! \brief paf::View::GetTexture: the texture called \p name of the XMB plugin
 \p view (a handle from paf_view_find), for example system_plugin's
 "tex_notification_caution".  The texture handle (a paf::SurfaceRCPtr) is
 written to \p *texture, 0 when there is no such texture; the return value
 is \p texture.  The handle holds a reference that can't be released (its
 destructor isn't exported), so look a texture up once and keep it. */
u32 *paf_view_get_texture(u32 *texture, u32 view, const char *name);

/*! \brief Show a notification with a given icon (vshcommon_A20E43DB; the
 call vshtask_notify makes with "tex_notification_info").
 Use vshNotifyIcon(); the arguments other than \p texture and \p text are
 passed as the XMB passes them. */
s32 vshcommon_notify_texture(s32 zero, const char *event, s32 zero2, u32 *texture,
                             u32 *texture2, const char *empty, const char *empty2,
                             float zero_f, const u16 *text, s32 zero3, s32 looped,
                             s32 zero4);

/*! \brief Show a notification with the icon \p texture (from
 paf_view_get_texture) and the UTF-16 \p text.  Returns what the XMB
 returns (0 when shown).  Works from a plugin's own thread (RPCS3's XMB,
 4.92) and from paf's UI thread (ArtemisPS3-PRX, on a 4.84 console). */
static inline s32 vshNotifyIcon(u32 texture, const u16 *text)
{
	u32 none = 0;

	return vshcommon_notify_texture(0, "", 0, &texture, &none, "", "", 0.0f, text, 0, 0, 0);
}

#ifdef __cplusplus
}
#endif

#endif /* __VSH_VSH_H__ */
