/* k2flat exposes no read-only lookup using the writer's FAT matching rules.
   Compile its writer here so the probe and create_file share the same find().
   The stream reader can truncate an unrelated long name to an 8.3 match. */
#include "fat/k2_write.c"

bool k2_lookup_destination(const char *name, bool *exists)
{
    if (!begin_volume() || !want_name(name) || !good_name())
        return false;
    need = 0;  /* Lookup only, as in change_dir. No directory slots needed. */
    if (!find() || (found && (found_attr & 0x10)) || (!found && alias_used))
        return false;
    *exists = found;
    return true;
}
