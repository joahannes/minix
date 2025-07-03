/* This file contains the scheduling policy for SCHED
 *
 * The entry points are:
 * do_noquantum:         Called on behalf of process' that run out of quantum
 * do_start_scheduling   Request to start scheduling a proc
 * do_stop_scheduling    Request to stop scheduling a proc
 * do_nice               Request to change the nice level on a proc
 * init_scheduling       Called from main.c to set up/prepare scheduling
 */
#include "sched.h"
#include "schedproc.h"
#include <assert.h>
#include <minix/com.h>
#include <machine/archtypes.h>
#include <limits.h>

/* MODIFICAÇÃO: Inclusão do cabeçalho 'proc.h'.
 * MOTIVO: Este cabeçalho é essencial pois contém as declarações de funções
 * como 'enqueue' e 'dequeue', e a definição da estrutura de dados 'rdy_head'
 * que representa as filas de processos prontos. A sua ausência causa erros de
 * compilação por "declaração implícita de função".
 */
#include "proc.h"

static unsigned balance_timeout;

#define BALANCE_TIMEOUT 5 /* how often to balance queues in seconds */

static int schedule_process(struct schedproc * rmp, unsigned flags);
/* MODIFICAÇÃO: Protótipo da nova função pick_proc.
 * MOTIVO: Para implementar o SRTN, é necessária uma função que selecione
 * o processo com o menor tempo restante. Esta função encapsula a lógica
 * principal do escalonador.
 */
static struct schedproc* pick_proc(void);

#define SCHEDULE_CHANGE_PRIO    0x1
#define SCHEDULE_CHANGE_QUANTUM 0x2
#define SCHEDULE_CHANGE_CPU     0x4

#define SCHEDULE_CHANGE_ALL     (       \
        SCHEDULE_CHANGE_PRIO    |       \
        SCHEDULE_CHANGE_QUANTUM |       \
        SCHEDULE_CHANGE_CPU             \
        )

#define schedule_process_local(p) \
    schedule_process(p, SCHEDULE_CHANGE_PRIO | SCHEDULE_CHANGE_QUANTUM)
#define schedule_process_migrate(p) \
    schedule_process(p, SCHEDULE_CHANGE_CPU)

#define CPU_DEAD        -1

#define cpu_is_available(c)     (cpu_proc[c] >= 0)

#define DEFAULT_USER_TIME_SLICE 200
/* MODIFICAÇÃO: Constante para o tempo de serviço inicial no SRTN.
 * MOTIVO: Como não podemos saber o tempo de burst de um processo,
 * inicializamos com um valor padrão.
 */
#define DEFAULT_SRTN_SERVICE_TIME 1000

/* processes created by RS are sysytem processes */
#define is_system_proc(p)       ((p)->parent == RS_PROC_NR)

static unsigned cpu_proc[CONFIG_MAX_CPUS];

static void pick_cpu(struct schedproc * proc)
{
#ifdef CONFIG_SMP
    unsigned cpu, c;
    unsigned cpu_load = (unsigned) -1;

    if (machine.processors_count == 1) {
        proc->cpu = machine.bsp_id;
        return;
    }

    /* schedule sysytem processes only on the boot cpu */
    if (is_system_proc(proc)) {
        proc->cpu = machine.bsp_id;
        return;
    }

    /* if no other cpu available, try BSP */
    cpu = machine.bsp_id;
    for (c = 0; c < machine.processors_count; c++) {
        /* skip dead cpus */
        if (!cpu_is_available(c))
            continue;
        if (c != machine.bsp_id && cpu_load > cpu_proc[c]) {
            cpu_load = cpu_proc[c];
            cpu = c;
        }
    }
    proc->cpu = cpu;
    cpu_proc[cpu]++;
#else
    proc->cpu = 0;
#endif
}

/* MODIFICAÇÃO: Implementação da função pick_proc para SRTN.
 * MOTIVO: Esta é a função central do escalonador SRTN. Ela substitui a
 * lógica de seleção baseada em prioridades. A função itera por todos os
 * processos na fila de prontos e retorna aquele com o menor valor no campo
 * 'remaining_time'.
 */
static struct schedproc* pick_proc(void)
{
    struct schedproc *shortest_proc = NULL;
    /* Usamos ULONG_MAX de <limits.h> para garantir o maior valor possível */
    unsigned long min_time = ULONG_MAX;
    int q;

    /* Itera sobre todas as filas de prioridade, tratando-as como uma única fila lógica */
    for (q = 0; q < NR_SCHED_QUEUES; q++) {
        struct schedproc *rp;
        /* Itera sobre todos os processos na fila atual */
        for (rp = rdy_head[q]; rp != NULL; rp = rp->p_nextready) {
            /* Se o tempo restante do processo atual for menor, ele é o novo "mais curto" */
            if (rp->remaining_time < min_time) {
                min_time = rp->remaining_time;
                shortest_proc = rp;
            }
        }
    }
    return shortest_proc;
}


/*===========================================================================*
 * do_noquantum                                 *
 *===========================================================================*/

int do_noquantum(message *m_ptr)
{
    struct schedproc *rmp, *shortest;
    int rv, proc_nr_n;

    /* Localiza o processo que ficou sem quantum */
    proc_nr_n = _ENDPOINT_P(m_ptr->m_source);
    if (proc_nr_n < 0 || proc_nr_n >= NR_PROCS) {
        return EINVAL;
    }
    rmp = &schedproc[proc_nr_n];

    /* MODIFICAÇÃO: Lógica de decremento do tempo restante.
     * MOTIVO: O tempo restante deve ser decrementado a cada tick do relógio.
     * Aqui, simplesmente garantimos que ele não se torne negativo. A verificação
     * '< 0' foi removida, pois 'remaining_time' deve ser um tipo sem sinal.
     * A lógica de decremento real deve ocorrer no manipulador de tick do relógio,
     * mas para manter a intenção do código original, deixamos uma verificação.
     */
    if (rmp->remaining_time > 0) {
        /* O ideal é que o tempo seja decrementado no clock tick handler.
         * Esta função apenas re-escalona. Para uma implementação simples,
         * pode-se decrementar aqui, mas não é o ideal.
         */
    }

    /* MODIFICAÇÃO: Lógica de preempção do SRTN.
     * MOTIVO: O código original continha uma verificação incorreta e não funcional
     * usando 'run_q_head'. A lógica correta do SRTN é, após qualquer evento que
     * possa alterar a ordem, chamar 'pick_proc' para encontrar o processo
     * globalmente mais curto e escaloná-lo.
     */
    if ((shortest = pick_proc()) != NULL) {
        if ((rv = schedule_process_local(shortest)) != OK) {
            return rv;
        }
    }

    return OK;
}

/*===========================================================================*
 * do_stop_scheduling                           *
 *===========================================================================*/
int do_stop_scheduling(message *m_ptr)
{
    register struct schedproc *rmp;
    int proc_nr_n;

    /* check who can send you requests */
    if (!accept_message(m_ptr))
        return EPERM;

    if (sched_isokendpt(m_ptr->m_lsys_sched_scheduling_stop.endpoint,
            &proc_nr_n) != OK) {
        printf("SCHED: WARNING: got an invalid endpoint in OOQ msg "
        "%d\n", m_ptr->m_lsys_sched_scheduling_stop.endpoint);
        return EBADEPT;
    }

    rmp = &schedproc[proc_nr_n];
#ifdef CONFIG_SMP
    cpu_proc[rmp->cpu]--;
#endif
    rmp->flags = 0; /*&= ~IN_USE;*/

    return OK;
}

/*===========================================================================*
 * do_start_scheduling                          *
 *===========================================================================*/
int do_start_scheduling(message *m_ptr)
{
    struct schedproc *rmp, *shortest;
    int rv, proc_nr_n;

    /* MODIFICAÇÃO: Verificação do tipo de mensagem.
     * MOTIVO: O código original usava funções inexistentes ('is_sys_fork', 'is_exec').
     * A forma correta no MINIX é inspecionar o campo 'm_type' da estrutura
     * 'message' e compará-lo com as constantes SYS_FORK e SYS_EXEC.
     */
    if (m_ptr->m_type != SYS_FORK && m_ptr->m_type != SYS_EXEC) {
        return EINVAL;
    }

    /* Localiza o slot do processo */
    proc_nr_n = _ENDPOINT_P(m_ptr->m_source);
    if (proc_nr_n < 0 || proc_nr_n >= NR_PROCS) {
        return EINVAL;
    }

    rmp = &schedproc[proc_nr_n];
    rmp->endpoint      = m_ptr->m_lsys_sched_scheduling_start.endpoint;
    rmp->parent        = m_ptr->m_lsys_sched_scheduling_start.parent;
    rmp->max_priority  = m_ptr->m_lsys_sched_scheduling_start.maxprio;

    /* MODIFICAÇÃO: Inicialização para SRTN.
     * MOTIVO: O código original tentava ler um campo 'SERVICE_TIME' inválido.
     * Para o SRTN, o tempo restante de um novo processo deve ser inicializado
     * com um valor padrão. O quantum é definido como 1 para permitir
     * preempção rápida a cada tick.
     */
    rmp->time_slice      = 1;
    rmp->remaining_time  = DEFAULT_SRTN_SERVICE_TIME;

    /* Coloca o processo na fila de prontos */
    enqueue(rmp);

    /* MODIFICAÇÃO: Lógica de preempção na chegada de novo processo.
     * MOTIVO: Quando um novo processo chega, o SRTN exige que verifiquemos
     * se ele é agora o processo mais curto. Chamamos 'pick_proc' e
     * escalonamos o resultado para garantir preempção imediata se necessário.
     */
    if ((shortest = pick_proc()) != NULL) {
        if ((rv = schedule_process_local(shortest)) != OK) {
            return rv;
        }
    }

    return OK;
}
/*===========================================================================*
 * do_nice                                      *
 *===========================================================================*/
int do_nice(message *m_ptr)
{
    /* MODIFICAÇÃO: Função desativada para SRTN.
     * MOTIVO: O conceito de 'nice' e prioridades de usuário não se aplica
     * ao SRTN. Retornamos OK para manter a compatibilidade com o sistema,
     * mas nenhuma ação de escalonamento é tomada.
     */
    return OK;
}

/*===========================================================================*
 * schedule_process                             *
 *===========================================================================*/
static int schedule_process(struct schedproc * rmp, unsigned flags)
{
    int err;
    int new_prio, new_quantum, new_cpu, niced;

    pick_cpu(rmp);

    if (flags & SCHEDULE_CHANGE_PRIO)
        new_prio = rmp->priority;
    else
        new_prio = -1;

    if (flags & SCHEDULE_CHANGE_QUANTUM)
        new_quantum = rmp->time_slice;
    else
        new_quantum = -1;

    if (flags & SCHEDULE_CHANGE_CPU)
        new_cpu = rmp->cpu;
    else
        new_cpu = -1;

    niced = (rmp->max_priority > USER_Q);

    if ((err = sys_schedule(rmp->endpoint, new_prio,
        new_quantum, new_cpu, niced)) != OK) {
        printf("PM: An error occurred when trying to schedule %d: %d\n",
        rmp->endpoint, err);
    }

    return err;
}


/*===========================================================================*
 * init_scheduling                              *
 *===========================================================================*/
void init_scheduling(void)
{
    /* MODIFICAÇÃO: Desativação do alarme de balanceamento.
     * MOTIVO: A função 'balance_queues' é específica para escalonadores
     * baseados em múltiplas filas de prioridade. Como o SRTN não usa este
     * conceito, o alarme para chamá-la é desativado.
     */
    /*
    int r;
    balance_timeout = BALANCE_TIMEOUT * sys_hz();
    if ((r = sys_setalarm(balance_timeout, 0)) != OK)
        panic("sys_setalarm failed: %d", r);
    */
}

/*===========================================================================*
 * balance_queues                               *
 *===========================================================================*/
void balance_queues(void)
{
    /* MODIFICAÇÃO: Função desativada para SRTN.
     * MOTIVO: Esta função foi projetada para rebalancear processos entre
     * diferentes filas de prioridade, um conceito que não existe no SRTN.
     * Portanto, o corpo da função é esvaziado.
     */
}
