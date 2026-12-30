// Compiled in k2flat's FAT writer translation unit to reuse its volume and
// sector cache. These calls only publish new directory entries.
#define FM_DEST_EXISTS 0x40

static bool unused_name(const char *name)
{
    if (!want_name(name) || !good_name())
        return fail(K2_FILE_BAD_NAME);
    need = 0;
    if (!find())
        return false;
    return !(found || alias_used) || fail(FM_DEST_EXISTS);
}

static void dot_entry(unsigned at, bool parent, unsigned long cluster)
{
    far_fill((far_t)sec + at, ' ', 11);
    sec[at] = '.';
    if (parent)
        sec[at + 1] = '.';
    sec[at + 11] = K2_DIR_FOLDER;
    put16(at + 20, (unsigned)(cluster >> 16));
    put16(at + 24, DATE);
    put16(at + 26, (unsigned)cluster);
}

bool fm_mkdir(const char *name)
{
    if (!begin_writing() || !unused_name(name))
        return false;

    need = 1;
    if (!only83)
    {
        need += (want_len + 12) / 13;
        make_alias();
    }
    if (!find())
        return false;

    // Initialize the new cluster before linking it into the parent directory.
    first = take_cluster();
    size = 0;
    if (!first || !flush())
        return false;
    cached = NONE;
    far_fill((far_t)sec, 0, 512);
    dot_entry(0, false, first);
    dot_entry(32, true, vol->folder == vol->root ? 0 : vol->folder);
    unsigned long lba = first_sector(first);
    if (!put_sector(lba))
        return false;
    far_fill((far_t)sec, 0, 512);
    for (char i = 1; i < per_clus; i++)
        if (!put_sector(lba + i))
            return false;

    if (new_entry(K2_DIR_FOLDER))
        return flush() && end_writing();

    char why = k2_load_error;
    if (why == K2_FILE_CARD_FULL || why == K2_FILE_BAD_NAME)
        if (free_chain(first))
            end_writing();
    return fail(why);
}

bool fm_check_entry(const K2DirEntry *entry)
{
    if (!begin_volume())
        return false;
    need = 0;
    if (!want_name(entry->name))
        return fail(K2_FILE_BAD_NAME);
    if (!find())
        return false;
    // The public directory loader clips long names. Confirm the record refers
    // to the same FAT entry before acting on the displayed name.
    return (found && found_clus == entry->cluster && found_attr == entry->attr &&
            get32(found_at + 28) == entry->size) || fail(K2_FILE_NOT_FOUND);
}

bool fm_rename(const K2DirEntry *source, const char *name)
{
    if (!fm_check_entry(source))
        return false;
    if (found_attr & K2_DIR_READ_ONLY)
        return fail(K2_FILE_LOCKED);

    unsigned long old_sector = found_sector;
    unsigned old_offset = found_at;
    bool had_long_name = lstate == 1;
    unsigned long long_cluster = lclus;
    char long_sector = lsect;
    unsigned long_offset = lat;
    char metadata[21];
    far_read(metadata, (far_t)sec + old_offset + 11, sizeof(metadata));

    if (!begin_writing() || !unused_name(name))
        return false;
    need = 1;
    if (!only83)
    {
        need += (want_len + 12) / 13;
        make_alias();
    }
    if (!find())
        return false;

    first = source->cluster;
    size = source->size;
    if (!new_entry(source->attr))
        return false;
    far_write((far_t)sec + new_entry_offset + 11, metadata, sizeof(metadata));
    dirty = true;

    // If both entries share a sector, this modifies them in one write.
    // Otherwise get_sector publishes the new entry before retiring the old one.
    // The FAT chain is shared only during that transition and is never freed.
    if (!get_sector(old_sector))
        return false;
    sec[old_offset] = 0xe5;
    dirty = true;
    if (!flush())
        return false;

    if (had_long_name)
    {
        while (first_sector(long_cluster) + long_sector != old_sector ||
               long_offset != old_offset)
        {
            if (!get_sector(first_sector(long_cluster) + long_sector))
                return false;
            sec[long_offset] = 0xe5;
            dirty = true;
            if (!step(&long_cluster, &long_sector, &long_offset))
                return false;
        }
    }
    return flush() && end_writing();
}

static bool copy_chain(unsigned long cluster, unsigned long remaining)
{
    static char buffer[512];
    while (remaining)
    {
        if (cluster < 2 || cluster >= clusters)
            return fail(K2_FILE_READ_ERROR);
        unsigned long lba = first_sector(cluster);
        for (char i = 0; i < per_clus && remaining; i++)
        {
            unsigned count = remaining < sizeof(buffer) ? (unsigned)remaining : sizeof(buffer);
            if (!get_sector(lba + i))
                return false;
            far_read(buffer, (far_t)sec, count);
            if (!write_file(buffer, count))
                return false;
            remaining -= count;
        }
        if (remaining && !next_cluster(&cluster))
            return false;
    }
    return true;
}

bool fm_copy(const K2DirEntry *source, const char *folder, const char *name)
{
    if (!fm_check_entry(source))
        return false;
    if (found_attr & K2_DIR_FOLDER)
        return fail(K2_FILE_LOCKED);

    unsigned long origin = vol->folder;
    bool ok = change_dir(folder) && begin_writing() && unused_name(name) &&
              create_file(name);
    if (ok)
    {
        if (copy_chain(source->cluster, source->size))
            ok = finish_file();
        else
        {
            char why = k2_load_error;
            // A failed copy has no visible destination entry.
            k2_writing = false;
            if (why != K2_FILE_WRITE_ERROR && free_chain(first))
                end_writing();
            ok = fail(why);
        }
    }
    vol->folder = origin;
    return ok;
}
