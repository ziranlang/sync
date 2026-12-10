import { native } from "ziran/host";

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

export const emptyOutbox: () => Outbox = native("sync.emptyOutbox");
const isOutbox: (value: unknown) => boolean = native("sync.validOutbox");

export function validOutbox(value: unknown): value is Outbox {
  return isOutbox(value);
}

// Replacing a queued identity allocates a fresh sequence. Acknowledging an
// earlier upload cannot remove an edit made while that upload was in flight.
export const enqueue: (before: Outbox, changes: Write[]) => Outbox | undefined =
  native("sync.enqueue");
export const acknowledge: (before: Outbox, sequences: number[]) => Outbox | undefined =
  native("sync.acknowledge");
