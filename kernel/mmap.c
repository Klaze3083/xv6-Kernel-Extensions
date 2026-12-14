#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"
#include "fs.h"
#include "sleeplock.h"
#include "file.h"
#include "stat.h"
#include "fcntl.h"


// Find the VMA containing the given virtual address.

static struct vma *
findvma(struct proc *p, uint64 addr)
{
    for (int i = 0; i < NVMA; i++) {

        struct vma *v = &p->vmas[i];

        if (v->file &&
            addr >= v->addr &&
            addr - v->addr < PGROUNDUP(v->len)) {

            return v;
        }
    }

    return 0;
}


// Create a file-backed virtual memory mapping.

uint64
sys_mmap(void)
{
    struct proc *p = myproc();

    struct file *f;

    uint64 hint, len, offset;

    int prot, flags, fd;

    argaddr(0, &hint);
    argaddr(1, &len);
    argint(2, &prot);
    argint(3, &flags);
    argint(4, &fd);
    argaddr(5, &offset);

    // Validate arguments.

    if (hint || offset || !len ||
        len > TRAPFRAME - MMAPBASE ||
        !prot ||
        (prot & ~(PROT_READ | PROT_WRITE)) ||
        (flags != MAP_SHARED && flags != MAP_PRIVATE) ||
        fd < 0 || fd >= NOFILE) {

        return -1;
    }

    f = p->ofile[fd];

    if (!f ||
        f->type != FD_INODE ||
        !f->readable ||
        (flags == MAP_SHARED &&
         (prot & PROT_WRITE) &&
         !f->writable)) {

        return -1;
    }

    // Only regular files are supported.

    ilock(f->ip);

    int regular = f->ip->type == T_FILE;

    iunlock(f->ip);

    if (!regular)
        return -1;

    // Find an unused VMA.

    struct vma *slot = 0;

    for (int i = 0; i < NVMA; i++) {

        if (!p->vmas[i].file) {

            slot = &p->vmas[i];

            break;
        }
    }

    if (!slot)
        return -1;

    // Find a free range of virtual addresses.

    uint64 base = MMAPBASE;
    uint64 size = PGROUNDUP(len);

    for (;;) {

        if (base >= TRAPFRAME ||
            size > TRAPFRAME - base) {

            return -1;
        }

        uint64 next = base;

        for (int i = 0; i < NVMA; i++) {

            struct vma *v = &p->vmas[i];

            if (v->file &&
                base < v->addr + PGROUNDUP(v->len) &&
                v->addr < base + size) {

                uint64 end = v->addr + PGROUNDUP(v->len);

                if (end > next)
                    next = end;
            }
        }

        if (next == base)
            break;

        base = next;
    }

    // Save VMA information.
    // Do not allocate physical memory.

    slot->addr = base;
    slot->len = len;
    slot->offset = 0;
    slot->prot = prot;
    slot->flags = flags;

    slot->file = filedup(f);

    return base;
}


// Handle a page fault in an mmap region.

uint64
mmapfault(struct proc *p, uint64 addr, int write)
{
    struct vma *v = findvma(p, addr);

    if (!v)
        return 0;

    // Check mapping permissions.

    if (write && !(v->prot & PROT_WRITE))
        return 0;

    if (!write && !(v->prot & (PROT_READ | PROT_WRITE)))
        return 0;

    uint64 va = PGROUNDDOWN(addr);

    if (ismapped(p->pagetable, va))
        return 0;

    // Allocate physical memory on demand.

    char *mem = kalloc();

    if (!mem)
        return 0;

    memset(mem, 0, PGSIZE);

    // Calculate file offset for this page.

    uint64 off = v->offset + va - v->addr;

    uint64 remaining = v->len - (va - v->addr);

    uint n = remaining < PGSIZE ?
             remaining : PGSIZE;

    int r = 0;

    // Read file contents into the allocated page.

    ilock(v->file->ip);

    if (off < v->file->ip->size) {

        r = readi(v->file->ip,
                  0,
                  (uint64)mem,
                  off,
                  n);
    }

    iunlock(v->file->ip);

    // Set page-table permissions.

    int perm = PTE_U | PTE_R;

    if (v->prot & PROT_WRITE)
        perm |= PTE_W;

    if (r < 0 ||
        mappages(p->pagetable,
                 va,
                 PGSIZE,
                 (uint64)mem,
                 perm) < 0) {

        kfree(mem);

        return 0;
    }

    return (uint64)mem;
}


// Prepare lazy mapped pages used as syscall buffers.
// This must run before acquiring filesystem or pipe locks.

int
mmap_prefault(uint64 addr, uint64 len, int write)
{
    if (!len || addr < MMAPBASE)
        return 0;

    if (addr >= TRAPFRAME ||
        len > TRAPFRAME - addr) {

        return -1;
    }

    struct proc *p = myproc();

    for (uint64 va = PGROUNDDOWN(addr);
         va < addr + len;
         va += PGSIZE) {

        struct vma *v = findvma(p, va);

        if (!v ||
            (write && !(v->prot & PROT_WRITE))) {

            return -1;
        }

        if (!walkaddr(p->pagetable, va) &&
            !mmapfault(p, va, write)) {

            return -1;
        }
    }

    return 0;
}


// Write dirty shared pages back to the underlying file.

static int
flush(struct proc *p,
      struct vma *v,
      uint64 start,
      uint64 end)
{
    if (v->flags != MAP_SHARED ||
        !(v->prot & PROT_WRITE)) {

        return 0;
    }

    for (uint64 va = start; va < end; va += PGSIZE) {

        pte_t *pte = walk(p->pagetable, va, 0);

        // Skip absent or unmodified pages.

        if (!pte ||
            !(*pte & PTE_V) ||
            !(*pte & PTE_D)) {

            continue;
        }

        uint64 off = v->offset + va - v->addr;

        uint64 n = v->len - (va - v->addr);

        if (n > PGSIZE)
            n = PGSIZE;

        // Write one filesystem block per transaction.

        for (uint64 done = 0; done < n;) {

            uint chunk = n - done < BSIZE ?
                         n - done : BSIZE;

            begin_op();

            ilock(v->file->ip);

            uint size = v->file->ip->size;

            // Do not persist bytes beyond the file's EOF.

            if (off + done >= size) {

                iunlock(v->file->ip);

                end_op();

                break;
            }

            if (chunk > size - (off + done))
                chunk = size - (off + done);

            int r = writei(v->file->ip,
                           0,
                           PTE2PA(*pte) + done,
                           off + done,
                           chunk);

            iunlock(v->file->ip);

            end_op();

            if (r != chunk)
                return -1;

            done += chunk;
        }

        // Page is no longer dirty.

        *pte &= ~PTE_D;
    }

    return 0;
}


// Unmap an existing VMA or a portion of it.

uint64
sys_munmap(void)
{
    uint64 addr, len;

    struct proc *p = myproc();

    argaddr(0, &addr);
    argaddr(1, &len);

    if (addr % PGSIZE ||
        !len ||
        addr >= TRAPFRAME ||
        len > TRAPFRAME - addr) {

        return -1;
    }

    struct vma *v = findvma(p, addr);

    if (!v)
        return -1;

    uint64 end = addr + PGROUNDUP(len);

    uint64 vend = v->addr + PGROUNDUP(v->len);

    // Only allow prefix, suffix or whole-region unmapping.

    if (end > vend ||
        (addr != v->addr && end != vend)) {

        return -1;
    }

    // Write back any modified shared data.

    if (flush(p, v, addr, end) < 0)
        return -1;

    // Release mapped physical pages.

    uvmunmap(p->pagetable,
             addr,
             (end - addr) / PGSIZE,
             1);

    // Entire region removed.

    if (addr == v->addr && end == vend) {

        fileclose(v->file);

        memset(v, 0, sizeof(*v));

    // Beginning of region removed.

    } else if (addr == v->addr) {

        v->offset += end - addr;

        v->len -= end - addr;

        v->addr = end;

    // End of region removed.

    } else {

        v->len = addr - v->addr;
    }

    return 0;
}


// Clean up all memory mappings during exit or exec.

void
vmacleanup(struct proc *p)
{
    for (int i = 0; i < NVMA; i++) {

        struct vma *v = &p->vmas[i];

        if (!v->file)
            continue;

        uint64 size = PGROUNDUP(v->len);

        if (flush(p,
                  v,
                  v->addr,
                  v->addr + size) < 0) {

            printk("mmap: write-back failed for pid %d\n",
                   p->pid);
        }

        uvmunmap(p->pagetable,
                 v->addr,
                 size / PGSIZE,
                 1);

        fileclose(v->file);

        memset(v, 0, sizeof(*v));
    }
}


// Copy mappings from a parent process to its child.

int
vmafork(struct proc *parent, struct proc *child)
{
    // Copy pages that have already been loaded.

    for (int i = 0; i < NVMA; i++) {

        struct vma *v = &parent->vmas[i];

        if (!v->file)
            continue;

        for (uint64 va = v->addr;
             va < v->addr + PGROUNDUP(v->len);
             va += PGSIZE) {

            pte_t *pte = walk(parent->pagetable, va, 0);

            if (!pte || !(*pte & PTE_V))
                continue;

            char *mem = kalloc();

            if (!mem)
                goto fail;

            memmove(mem,
                    (void *)PTE2PA(*pte),
                    PGSIZE);

            if (mappages(child->pagetable,
                         va,
                         PGSIZE,
                         (uint64)mem,
                         PTE_FLAGS(*pte) & ~PTE_D) < 0) {

                kfree(mem);

                goto fail;
            }
        }
    }

    // Copy VMA metadata and retain file references.

    for (int i = 0; i < NVMA; i++) {

        if (parent->vmas[i].file) {

            child->vmas[i] = parent->vmas[i];

            filedup(child->vmas[i].file);
        }
    }

    return 0;

fail:

    // Roll back partial page allocation on failure.

    for (int i = 0; i < NVMA; i++) {

        if (parent->vmas[i].file) {

            uvmunmap(child->pagetable,
                     parent->vmas[i].addr,
                     PGROUNDUP(parent->vmas[i].len) / PGSIZE,
                     1);
        }
    }

    return -1;
}
