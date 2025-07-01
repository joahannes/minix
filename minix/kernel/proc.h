#ifndef PROC_H
#define PROC_H

#include <minix/const.h>
#include <sys/cdefs.h>

#ifndef __ASSEMBLY__

/* Here is the declaration of the process table. It contains all process
 * data, including registers, flags, scheduling priority, memory map,
 * accounting, message passing (IPC) information, and so on.
 *
 * Many assembly code routines reference fields in it. The offsets to these
 * fields are defined in the assembler include file sconst.h. When changing
 * struct proc, be sure to change sconst.h to match.
 */
#include <minix/com.h>
#include <minix/portio.h>
#include "const.h"
#include "priv.h"

struct proc {
  struct stackframe_s p_reg;    /* process' registers saved in stack frame */
  struct segframe     p_seg;    /* segment descriptors */
  proc_nr_t           p_nr;     /* number of this process (for fast access) */
  struct priv        *p_priv;   /* system privileges structure */
  volatile u32_t      p_rts_flags;   /* process is runnable only if zero */
  volatile u32_t      p_misc_flags;  /* flags that do not suspend the process */

  char                p_priority;      /* current process priority */
  u64_t               p_cpu_time_left; /* time left to use the CPU */
  unsigned            p_quantum_size_ms; /* assigned time quantum in ms */
  struct proc        *p_scheduler;    /* scheduler process (NULL for kernel sched) */
  unsigned            p_cpu;          /* CPU on which the process runs (0 in UP) */

  /* Accounting statistics that get passed to the process' scheduler */
  struct {
        u64_t enter_queue;      /* time when enqueued (CPU cycles) */
        u64_t time_in_queue;    /* time spent in run queue (CPU cycles) */
        unsigned long dequeues;
        unsigned long ipc_sync;
        unsigned long ipc_async;
        unsigned long preempted;
  } p_accounting;

  clock_t             p_dequeued;   /* uptime at which process was last dequeued */

  clock_t             p_user_time;  /* user time in ticks */
  clock_t             p_sys_time;   /* sys time in ticks */

  clock_t             p_virt_left;  /* number of ticks left on virtual timer */
  clock_t             p_prof_left;  /* number of ticks left on profile timer */

  u64_t               p_cycles;       /* total CPU cycles consumed */
  u64_t               p_kcall_cycles; /* kernel call cycles caused by this proc */
  u64_t               p_kipc_cycles;  /* IPC call cycles caused by this proc */

  u64_t               p_tick_cycles;  /* cycles accumulated up to a clock tick */
  struct cpuavg       p_cpuavg;       /* running CPU usage average (for ps) */

  struct proc        *p_nextready;   /* pointer to next ready process (MLQ scheduling) */
  struct proc        *p_fifo_next;   /* pointer to next process in FIFO ready queue */

  /* IPC send/receive queue links and endpoints */
  struct proc        *p_caller_q;    /* head of list of procs wishing to send */
  struct proc        *p_q_link;      /* link to next proc wishing to send */
  endpoint_t          p_getfrom_e;   /* from whom does this process want to receive? */
  endpoint_t          p_sendto_e;    /* to whom does this process want to send? */

  sigset_t            p_pending;     /* bit map of pending kernel signals */

  char                p_name[PROC_NAME_LEN]; /* name of the process, null-terminated */

  endpoint_t          p_endpoint;    /* endpoint number, generation-aware */

  /* Message buffers for blocked sending/receiving */
  message             p_sendmsg;       /* message from this process if SENDING */
  message             p_delivermsg;    /* message for this process if MF_DELIVERMSG */
  vir_bytes           p_delivermsg_vir;/* virtual address where proc wants message */

  /* VM request state (for pagefaults, etc.) */
  struct {
        struct proc   *nextrestart;   /* next in VM restart chain */
        struct proc   *nextrequestor; /* next in VM request chain */
#define VMSTYPE_SYS_NONE    0    /* no suspended operation */
#define VMSTYPE_KERNELCALL  1    /* suspended kernel call */
#define VMSTYPE_DELIVERMSG  2    /* deliver message (asynchronous) */
#define VMSTYPE_MAP         3    /* memory mapping */
        int           type;           /* type of suspended operation */
        union ixfer_saved {
                /* VMSTYPE_KERNELCALL: saved kernel call request message */
                message   reqmsg;
        } saved;
        /* Parameters of request to VM */
        int           req_type;
        endpoint_t    target;
        union ixfer_params {
                struct {
                        vir_bytes start, length;  /* memory range for VM check */
                        u8_t      writeflag;      /* nonzero if write access */
                } check;
        } params;
        /* VM result when available */
        int           vmresult;
        /* If the suspended operation is a kernel call, its details may be stored */
  } p_vmrequest;

  int                 p_found;   /* consistency check variable */
  int                 p_magic;   /* magic number to validate proc pointer */

  /* Deferred system call arguments (if MF_SC_DEFER is set) */
  struct { reg_t r1, r2, r3; } p_defer;

#if DEBUG_TRACE
  int p_schedules;              /* scheduling count (for debugging) */
#endif
};

#endif /* __ASSEMBLY__ */

/* Bits for the runtime flags (p_rts_flags). A process is runnable iff p_rts_flags == 0. */
#define RTS_SLOT_FREE    0x01    /* process slot is free (unused) */
#define RTS_PROC_STOP    0x02    /* process has been stopped (for debugging) */
#define RTS_SENDING      0x04    /* process blocked trying to send */
#define RTS_RECEIVING    0x08    /* process blocked trying to receive */
#define RTS_SIGNALED     0x10    /* new kernel signal arrived, process is to be signaled */
#define RTS_SIG_PENDING  0x20    /* process is unready while signal is being processed */
#define RTS_P_STOP       0x40    /* process is being traced (PT_STOP) */
#define RTS_NO_PRIV      0x80    /* process has no privileges (prevent from running) */
#define RTS_NO_ENDPOINT  0x100   /* process cannot send or receive messages */
#define RTS_VMINHIBIT    0x200   /* not scheduled until page table is set by VM */
#define RTS_PAGEFAULT    0x400   /* process has an unhandled page fault */
#define RTS_VMREQUEST    0x800   /* originator of a VM memory request */
#define RTS_VMREQTARGET  0x1000  /* target of a VM memory request */
#define RTS_PREEMPTED    0x4000  /* process was preempted by a higher priority proc */
#define RTS_NO_QUANTUM   0x8000  /* process ran out of quantum (timeslice exhausted) */
#define RTS_BOOTINHIBIT  0x10000 /* not runnable until VM has initialized it */

/* A process is runnable iff p_rts_flags == 0. */
#define rts_f_is_runnable(flg)   ((flg) == 0)
#define proc_is_runnable(p)      (rts_f_is_runnable((p)->p_rts_flags))
#define proc_is_preempted(p)     (((p)->p_rts_flags & RTS_PREEMPTED) != 0)
#define proc_no_quantum(p)       (((p)->p_rts_flags & RTS_NO_QUANTUM) != 0)
#define proc_ptr_ok(p)           ((p)->p_magic == PMAGIC)
#define proc_used_fpu(p)         (((p)->p_misc_flags & MF_FPU_INITIALIZED) != 0)

/* Test whether the process is scheduled by the kernel's default policy. */
#define proc_kernel_scheduler(p)   ((p)->p_scheduler == NULL || (p)->p_scheduler == (p))

/* Macro to determine on which endpoint a process is blocked (if any).
 * Returns endpoint (or NONE if not blocked). Must check SENDING first,
 * then RECEIVING (a process may have both RTS_SENDING and RTS_RECEIVING in case of SENDREC).
 */
#define P_BLOCKEDON(p)                                                \
        ( ((p)->p_rts_flags & RTS_SENDING) ? (p)->p_sendto_e :         \
            (((p)->p_rts_flags & RTS_RECEIVING) ? (p)->p_getfrom_e :   \
             NONE) )

/* These runtime flags can be tested and manipulated by the following macros. */
#define RTS_ISSET(rp, f)   (((rp)->p_rts_flags & (f)) == (f))

/* Set flag and remove from queue if the process was runnable. */
#define RTS_SET(rp, f)                                                   \
  do { u32_t old_flags = (rp)->p_rts_flags;                              \
       (rp)->p_rts_flags |= (f);                                         \
       if (rts_f_is_runnable(old_flags) && !proc_is_runnable(rp)) {      \
           fifo_remove(rp);   /* process blocked, remove from FIFO queue */ \
       }                                                                \
  } while (0)

/* Clear flag and enqueue if the process was not runnable but is now runnable. */
#define RTS_UNSET(rp, f)                                                 \
  do { u32_t old_flags = (rp)->p_rts_flags;                              \
       (rp)->p_rts_flags &= ~(f);                                        \
       if (!rts_f_is_runnable(old_flags) && proc_is_runnable(rp)) {      \
           fifo_enqueue(rp);  /* process runnable again, add to FIFO queue */ \
       }                                                                \
  } while (0)

/* Set all runtime flags to a new value, adjusting queue if needed. */
#define RTS_SETFLAGS(rp, new_f)                                          \
  do { if (proc_is_runnable(rp) && (new_f)) { fifo_remove(rp); }         \
       (rp)->p_rts_flags = (new_f);                                      \
  } while (0)

/* Miscellaneous process flags (p_misc_flags). */
#define MF_REPLY_PEND     0x001   /* reply to IPC request is pending */
#define MF_VIRT_TIMER     0x002   /* process-virtual timer is running */
#define MF_PROF_TIMER     0x004   /* process-virtual profile timer is running */
#define MF_KCALL_RESUME   0x008   /* processing a kernel call was interrupted,      \
                                     most likely due to VM intervention or long copy; \
                                     kernel call execution must be resumed */
#define MF_DELIVERMSG     0x040   /* copy out a message for this process before running */
#define MF_SIG_DELAY      0x080   /* send signal after existing send completes */
#define MF_SC_ACTIVE      0x100   /* syscall tracing: process is in a system call */
#define MF_SC_DEFER       0x200   /* syscall tracing: system call deferred */
#define MF_SC_TRACE       0x400   /* syscall tracing: trigger syscall events */
#define MF_FPU_INITIALIZED 0x1000 /* FPU registers are initialized for this process */
#define MF_SENDING_FROM_KERNEL 0x2000 /* the message sent by this process is from kernel space */
#define MF_CONTEXT_SET    0x4000 /* context is set, do not save on switch */
#define MF_SPROF_SEEN     0x8000 /* sampling profiler has seen this process */
#define MF_SENDA_VM_MISS  0x20000 /* process tried to receive an async message, but VM was changing sender's memory */
#define MF_STEP           0x40000 /* single-step (PT_STEP) flag for debugger */
#define MF_MSGFAILED      0x80000 /* an IPC message send/receive operation failed */
#define MF_NICED          0x100000 /* process priority has been lowered by user */

/* Magic process table address calculations and sanity checks. */
#define BEG_PROC_ADDR       (&proc[0])
#define BEG_USER_ADDR       (&proc[NR_TASKS])
#define END_PROC_ADDR       (&proc[NR_TASKS + NR_PROCS])

#define proc_addr(n)        (&(proc[NR_TASKS + (n)]))
#define proc_nr(p)          ((p)->p_nr)

#define isokprocn(n)        ((unsigned)((n) + NR_TASKS) < (NR_PROCS + NR_TASKS))
#define isemptyn(n)         isemptyp(proc_addr(n))
#define isemptyp(p)         (((p)->p_rts_flags & RTS_SLOT_FREE) != 0)
#define iskernelp(p)        ((p) < BEG_USER_ADDR)
#define iskerneln(n)        ((n) < 0)
#define isuserp(p)          isusern(proc_nr(p))
#define isusern(n)          ((n) >= 0)
#define isrootsysn(n)       ((n) == ROOT_SYS_PROC_NR)

#ifndef __ASSEMBLY__
EXTERN struct proc *fifo_head;                   /* head of ready FIFO queue */
EXTERN struct proc *fifo_tail;                   /* tail of ready FIFO queue */
EXTERN struct proc proc[NR_TASKS + NR_PROCS];    /* process table itself */

/* FIFO scheduler interface functions */
void fifo_enqueue(struct proc *p);
void fifo_remove(struct proc *p);
struct proc *fifo_dequeue(void);

/* IPC and system call interface */
int mini_send(struct proc *caller_ptr, endpoint_t dst_e, message *m_ptr, int flags);
#endif /* __ASSEMBLY__ */

#endif /* PROC_H */
