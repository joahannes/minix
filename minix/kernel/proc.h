/* Este é o cabeçalho da tabela de processos. Ele contém todos os dados
 * dos processos, incluindo registradores, flags, prioridade de escalonamento,
 * mapa de memória, informações de contabilidade, passagem de mensagens (IPC), etc.
 *
 * Muitas rotinas em assembly referenciam campos nesta estrutura. Os deslocamentos
 * para esses campos são definidos no arquivo de inclusão do montador sconst.h.
 * Ao alterar a struct proc, certifique-se de alterar sconst.h para corresponder.
 */
#ifndef PROC_H
#define PROC_H

#include <minix/const.h>
#include <minix/com.h>
#include "const.h"
#include "priv.h"

struct proc {
  struct stackframe_s p_reg;      /* registradores do processo salvos no stack frame */
  struct segframe p_seg;          /* descritores de segmento */
  proc_nr_t p_nr;                 /* número deste processo (para acesso rápido) */
  struct priv *p_priv;            /* privilégios do sistema */
  long p_rts_flags;               /* processo é executável apenas se as flags forem 0 */
  long p_misc_flags;              /* flags não relacionadas ao escalonamento */

  char p_priority;                /* prioridade de escalonamento */
  char p_max_priority;            /* prioridade máxima de escalonamento */
  char p_ticks_left;              /* número de ticks de escalonamento restantes */
  char p_quantum_size;            /* tamanho do quantum em ticks */

  /* =================================================================
   * MODIFICAÇÃO: Campos adicionados para o escalonador SRTN.
   * MOTIVO: Para implementar o SRTN, a estrutura do processo precisa
   * armazenar informações sobre o tempo de execução. As funções que você
   * forneceu (enqueue, dequeue) dependem destes campos.
   * =================================================================
   */
  clock_t p_service_time;         /* Tempo de burst total estimado para predição. */
  clock_t p_remaining_time;       /* Tempo restante de execução (chave do SRTN). */
  clock_t p_actual_burst;         /* Duração real do último burst de CPU (para predição). */
  clock_t p_wait_start_time;      /* Timestamp de entrada na fila (para aging). */
  struct proc *p_next;            /* Ponteiro para a fila única ordenada do SRTN, usado por enqueue/dequeue. */

  struct mem_map p_memmap; /* mapa de memória (T, D, S) */

  clock_t p_user_time;            /* tempo de usuário em ticks */
  clock_t p_sys_time;             /* tempo de sistema em ticks */

  /* O ponteiro p_nextready é do escalonador padrão. Pode ser obsoleto com a nova lógica SRTN. */
  struct proc *p_nextready;       /* ponteiro para o próximo processo pronto */
  
  struct proc *p_caller_q;        /* cabeça da lista de processos que desejam enviar */
  struct proc *p_q_link;          /* link para o próximo processo que deseja enviar */
  message *p_messbuf;             /* ponteiro para o buffer de mensagem passado */
  proc_nr_t p_getfrom;            /* de quem o processo quer receber? */
  endpoint_t p_sendto;            /* para quem o processo quer enviar? */

  sigset_t p_pending;             /* mapa de bits para sinais pendentes do kernel */

  char p_name;     /* nome do processo, incluindo \0 */
  endpoint_t p_endpoint;          /* número do endpoint, ciente da geração */
  int p_magic;                    /* verifica a validade dos ponteiros de processo */
};

/* Flags de processo */
#define NO_MAP          0x01    /* impede o processo de rodar */
#define SENDING         0x02    /* processo está enviando uma mensagem */
#define RECEIVING       0x04    /* processo está recebendo uma mensagem */
#define SIGNALED        0x08    /* processo está esperando por um sinal */
#define SIG_PENDING     0x10    /* sinal não reconhecido está pendente */
#define P_STOP          0x20    /* processo está parado */
#define NO_PRIV         0x40    /* processo não tem privilégios */
#define NO_ENDPOINT     0x80    /* processo não pode enviar ou receber mensagens */

/* Número mágico para verificações de validade da tabela de processos */
#define PMAGIC          0x504D4147

/* Macros para manipulação da tabela de processos */
#define proc_addr(n)      (&proc)
#define proc_nr(p)        ((p)->p_nr)
#define is_sys_proc(p)    ((p)->p_nr < 0)

/* Tabela de processos */
EXTERN struct proc proc;

/* =================================================================
 * MODIFICAÇÃO: Declaração da fila de prontos para SRTN.
 * MOTIVO: O escalonador SRTN que você está implementando usa uma única
 * fila ordenada, em vez das múltiplas filas de prioridade do MINIX padrão.
 * As variáveis 'rdy_head' e 'rdy_tail' são substituídas por 'run_q_head'
 * para corresponder às suas funções enqueue/dequeue/pick_proc.
 * =================================================================
 */
EXTERN struct proc *run_q_head; /* Cabeça da fila única de prontos para SRTN */

/* Declarações de fila obsoletas (para referência) */
/*
EXTERN struct proc *rdy_head;
EXTERN struct proc *rdy_tail;
*/

#endif /* PROC_H */
