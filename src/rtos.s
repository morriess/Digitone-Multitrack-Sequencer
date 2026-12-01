| SPDX-License-Identifier: GPL-2.0-or-later
| Multitrack: the OS 1.44 task and semaphore routines its note task uses (as DigiArp and Drum Mode found them).
| Multitrack's own names, so a build with those mods has no two of the same.
.text
.globl mt_os_task_create, mt_os_task_start, mt_os_sem_init, mt_os_sem_pend, mt_os_sem_post
mt_os_task_create: jmp 0x4000170c       | (tcb, fn, priority, stack, size)
mt_os_task_start:  jmp 0x40001758       | (tcb)
mt_os_sem_init:    jmp 0x400017dc       | (sem, count)
mt_os_sem_pend:    jmp 0x400017ea       | (sem)
mt_os_sem_post:    jmp 0x400018d0       | (sem)
