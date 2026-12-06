#pragma once

#define AEGIS_CONTROL_VERSION 1ul
#define AEGIS_CONTROL_GROUPS 4
#define AEGIS_CONTROL_AUDIT_BATCH 8ul

enum { AEGIS_CREATE, AEGIS_SPAWN, AEGIS_STATUS, AEGIS_RESTRICT, AEGIS_REMOVE, AEGIS_READ_AUDIT };
enum {
    AEGIS_EVENT_ATTACH = 1, AEGIS_EVENT_DETACH, AEGIS_EVENT_SYSCALL,
    AEGIS_EVENT_CAP_DENY, AEGIS_EVENT_QUOTA_DENY, AEGIS_EVENT_FAULT,
    AEGIS_EVENT_ALLOC_FAIL, AEGIS_EVENT_EXIT, AEGIS_EVENT_POLICY,
    AEGIS_EVENT_CREATE, AEGIS_EVENT_REMOVE
};
enum { AEGIS_ALLOC_STAGE = 1, AEGIS_ALLOC_DATA, AEGIS_ALLOC_TABLE, AEGIS_ALLOC_CLONE };
typedef struct aegis_limits {
    unsigned long page_limit, process_limit, syscall_mask;
} aegis_limits_t;
typedef struct aegis_status {
    unsigned long version, id, page_limit, pages, peak_pages;
    unsigned long process_limit, processes, syscall_mask;
    unsigned long quota_denied, capability_denied, allocation_failed;
} aegis_status_t;
typedef struct aegis_event {
    unsigned long sequence, time, group, pid, kind, detail, result, pages;
} aegis_event_t;
typedef struct aegis_audit_request {
    unsigned long after, capacity, events, count, lost;
} aegis_audit_request_t;

_Static_assert(sizeof(aegis_limits_t) == 24, "aegis limits ABI");
_Static_assert(sizeof(aegis_status_t) == 88, "aegis status ABI");
_Static_assert(sizeof(aegis_event_t) == 64, "aegis event ABI");
_Static_assert(sizeof(aegis_audit_request_t) == 40, "aegis audit ABI");
