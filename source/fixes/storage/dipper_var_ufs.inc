/* The dipper APFS data volume is a block device bounded to darwin's tail. */
#define DIPPER_VAR_BLOCK_SIZE 4096ULL
#define DIPPER_VAR_FIRST_BLOCK 3145728ULL
#define DIPPER_VAR_MINOR BLOCK_MAX_PARTS
#define DIPPER_VAR_BASE (DIPPER_VAR_FIRST_BLOCK * DIPPER_VAR_BLOCK_SIZE)

static bool dipper_var_enabled;
static uint32_t dipper_var_block_size = (uint32_t)DIPPER_VAR_BLOCK_SIZE;
static LCK_MTX_DECLARE(dipper_var_write_lock, &ufs_lck_grp);

static bool
dipper_var_device(dev_t dev)
{
    return dipper_var_enabled && (uint32_t)minor(dev) == DIPPER_VAR_MINOR;
}

static uint64_t
dipper_var_size(void)
{
    return ufs_part_bytes((uint32_t)ufs_write_part) - DIPPER_VAR_BASE;
}

static int
dipper_var_transfer(bool write, uint64_t offset, uint8_t *data, uint64_t len)
{
    uint32_t part = (uint32_t)ufs_write_part;
    uint64_t size = dipper_var_size();

    if (offset > size || len > size - offset) {
        return EINVAL;
    }
    if (!len) {
        return 0;
    }
    if (!write) {
        return ufs_read(part, DIPPER_VAR_BASE + offset, data, len);
    }

    // Serialize whole-block writes with read/modify/write of partial blocks.
    lck_mtx_lock(&dipper_var_write_lock);
    int error = 0;
    if (offset % DIPPER_VAR_BLOCK_SIZE == 0 && len % DIPPER_VAR_BLOCK_SIZE == 0) {
        error = ufs_write(part, DIPPER_VAR_BASE + offset, data, len);
    } else {
        uint8_t *block = kalloc_data(DIPPER_VAR_BLOCK_SIZE, Z_WAITOK);
        if (block == NULL) {
            error = ENOMEM;
        } else {
            while (len && !error) {
                uint64_t skip = offset % DIPPER_VAR_BLOCK_SIZE;
                uint64_t first = DIPPER_VAR_BASE + offset - skip;
                uint64_t take = MIN(len, DIPPER_VAR_BLOCK_SIZE - skip);
                error = ufs_read(part, first, block, DIPPER_VAR_BLOCK_SIZE);
                if (!error) {
                    memcpy(block + skip, data, take);
                    error = ufs_write(part, first, block, DIPPER_VAR_BLOCK_SIZE);
                }
                offset += take;
                data += take;
                len -= take;
            }
            kfree_data(block, DIPPER_VAR_BLOCK_SIZE);
        }
    }
    ufs_write_restore();
    lck_mtx_unlock(&dipper_var_write_lock);
    return error;
}

static void
dipper_var_strategy(buf_t bp)
{
    daddr64_t block = buf_blkno(bp);
    uint32_t block_size = dipper_var_block_size;
    uint32_t len = buf_count(bp);
    bool write = !(buf_flags(bp) & B_READ);
    uint64_t size = dipper_var_size();
    int error = EINVAL;
    caddr_t mapped;

    if (block >= 0 && (uint64_t)block <= size / block_size) {
        uint64_t offset = (uint64_t)block * block_size;
        if (len <= size - offset) {
            error = buf_map_range(bp, &mapped);
            if (!error) {
                error = dipper_var_transfer(write, offset, (uint8_t *)mapped, len);
                buf_unmap_range(bp);
            }
        }
    }
    buf_setresid(bp, error ? len : 0);
    if (error) {
        buf_seterror(bp, error);
    }
    buf_biodone(bp);
}

static int
dipper_var_ioctl(u_long cmd, caddr_t data)
{
    switch (cmd) {
    case DKIOCGETBLOCKSIZE:
        *(uint32_t *)data = dipper_var_block_size;
        return 0;
    case DKIOCSETBLOCKSIZE: {
        uint32_t size = *(const uint32_t *)data;
        if (size < 512 || size > DIPPER_VAR_BLOCK_SIZE || (size & (size - 1))) {
            return EINVAL;
        }
        dipper_var_block_size = size;
        return 0;
    }
    case DKIOCGETPHYSICALBLOCKSIZE:
        *(uint32_t *)data = (uint32_t)DIPPER_VAR_BLOCK_SIZE;
        return 0;
    case DKIOCGETBLOCKCOUNT:
        *(uint64_t *)data = dipper_var_size() / dipper_var_block_size;
        return 0;
    case DKIOCISWRITABLE:
        *(uint32_t *)data = 1;
        return 0;
    case DKIOCGETMAXBLOCKCOUNTREAD:
    case DKIOCGETMAXBLOCKCOUNTWRITE:
        *(uint64_t *)data = ufs_buffer_size / dipper_var_block_size;
        return 0;
    case DKIOCSYNCHRONIZE:
    case DKIOCSYNCHRONIZECACHE:
        // The paired loader completes every write only after its cache flush.
        lck_mtx_lock(&dipper_var_write_lock);
        lck_mtx_unlock(&dipper_var_write_lock);
        return 0;
    default:
        return ENOTTY;
    }
}
