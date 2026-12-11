import {
  zx_sync_empty_outbox,
  zx_sync_valid_outbox,
  zx_sync_enqueue,
  zx_sync_acknowledge
} from "./client.c";

// Payloads are immutable strings. Application schemas and transport encryption
// stay outside this module. Save this state atomically with the records it queues.
export interface Write {
  collection: string;
  id: string;
  document: string;
}

export interface PendingWrite extends Write {
  sequence: number;
}

export interface Outbox {
  [field: string]: unknown;
  version: number;
  next: number;
  writes: PendingWrite[];
}

export const emptyOutbox: () => Outbox = zx_sync_empty_outbox as () => Outbox;
const isOutbox: (value: unknown) => boolean = zx_sync_valid_outbox as (
  value: unknown
) => boolean;

export function validOutbox(value: unknown): value is Outbox {
  return isOutbox(value);
}

// Replacing a queued identity allocates a fresh sequence. Acknowledging an
// earlier upload cannot remove an edit made while that upload was in flight.
export const enqueue: (before: Outbox, changes: Write[]) => Outbox | undefined =
  zx_sync_enqueue as (before: Outbox, changes: Write[]) => Outbox | undefined;
export const acknowledge: (before: Outbox, sequences: number[]) => Outbox | undefined =
  zx_sync_acknowledge as (before: Outbox, sequences: number[]) => Outbox | undefined;
