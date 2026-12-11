export declare function zx_sync_empty_outbox(): unknown;

export declare function zx_sync_valid_outbox(value: unknown): unknown;

export declare function zx_sync_enqueue(before: unknown, changes: unknown): unknown;

export declare function zx_sync_acknowledge(
  before: unknown,
  sequences: unknown
): unknown;

export declare function zx_sync_create_inbox(since: unknown): unknown;
