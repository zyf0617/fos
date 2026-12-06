#pragma once
#include "sys.h"
#include "agent_control_abi.h"
#if AEGIS_CONTROL
static inline long aegis_create(const aegis_limits_t *limits)
{ return syscall(SYS_agentctl, AEGIS_CREATE, limits, 0); }
static inline long aegis_spawn(unsigned long group)
{ return syscall(SYS_agentctl, AEGIS_SPAWN, group, 0); }
static inline long aegis_status(unsigned long group, aegis_status_t *out)
{ return syscall(SYS_agentctl, AEGIS_STATUS, group, out); }
static inline long aegis_restrict(unsigned long group, const aegis_limits_t *limits)
{ return syscall(SYS_agentctl, AEGIS_RESTRICT, group, limits); }
static inline long aegis_remove(unsigned long group)
{ return syscall(SYS_agentctl, AEGIS_REMOVE, group, 0); }
static inline long aegis_audit(aegis_audit_request_t *request)
{ return syscall(SYS_agentctl, AEGIS_READ_AUDIT, request, 0); }
#endif
