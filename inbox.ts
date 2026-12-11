import { zx_sync_create_inbox } from "./client.c";
import type { Write } from "./outbox";

export interface RemoteWrite extends Write {
  updated_at: number;
  deleted_at: number;
}

export interface Page {
  version: number;
  cursor: string;
  records: RemoteWrite[];
}

export interface Progress {
  since: number;
  version: number;
  cursor: string;
  complete: boolean;
  count: number;
}

// Stage a whole download without exposing partial records or the staged state.
export const createInbox: (since: number) =>
  | {
      progress: () => Progress;
      records: () => RemoteWrite[];
      stage: (requestCursor: string, page: Page) => boolean;
    }
  | undefined = zx_sync_create_inbox as (since: number) =>
  | {
      progress: () => Progress;
      records: () => RemoteWrite[];
      stage: (requestCursor: string, page: Page) => boolean;
    }
  | undefined;
