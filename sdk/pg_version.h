/* SDK API version. Bump when a change can break existing games.
 * Games declare the version they were written against as `sdk_api` in game.ini.
 * PG_SDK_MINOR counts additive changes inside one API version (games need not care):
 *   1.1  pg_pad_info() / pg_pad_diag(), generic mapping for unknown pads, pad rescan and reconnect */
#ifndef PG_VERSION_H
#define PG_VERSION_H
#define PG_API_VERSION 1
#define PG_SDK_MINOR 1
#endif
