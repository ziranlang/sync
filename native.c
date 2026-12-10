#include "zx/json.h"

#include <math.h>

#define MAX_SEQUENCE 9007199254740991.0

enum { SINCE, VERSION, CURSOR, COMPLETE, ROWS, POSITIONS, CURSORS };

static ZxValue get(ZxRuntime *r, ZxValue object, const char *name) {
  return zx_get(r, object, zx_utf8(r, name));
}

static void set(ZxRuntime *r, ZxValue object, const char *name, ZxValue value) {
  zx_set(r, object, zx_utf8(r, name), value);
}

static void append(ZxRuntime *r, ZxValue array, ZxValue value) {
  zx_set(r, array, zx_number((double)array.heap->length), value);
}

static int integer(ZxValue value, double minimum) {
  return value.type == ZX_NUMBER && value.number >= minimum &&
         value.number <= MAX_SEQUENCE && floor(value.number) == value.number;
}

static int nonempty(ZxValue value) {
  return value.type == ZX_STRING && value.heap->length != 0;
}

static int valid_write(ZxRuntime *r, ZxValue write) {
  return write.type == ZX_OBJECT && nonempty(get(r, write, "collection")) &&
         nonempty(get(r, write, "id")) && get(r, write, "document").type == ZX_STRING;
}

static ZxValue key(ZxRuntime *r, ZxValue write) {
  ZxValue parts[] = {get(r, write, "collection"), get(r, write, "id")};
  return zx_json_stringify(r, zx_array(r, parts, 2));
}

static int valid_outbox(ZxRuntime *r, ZxValue before) {
  if (before.type != ZX_OBJECT) {
    return 0;
  }
  ZxValue version = get(r, before, "version"), next = get(r, before, "next"),
          writes = get(r, before, "writes");
  if (version.type != ZX_NUMBER || version.number != 1 || !integer(next, 1) ||
      writes.type != ZX_ARRAY) {
    return 0;
  }
  ZxValue seen = zx_object(r, NULL, NULL, 0);
  double previous = 0;
  for (size_t i = 0; i < writes.heap->length; i++) {
    ZxValue row = writes.heap->items[i];
    if (!valid_write(r, row)) {
      return 0;
    }
    ZxValue sequence = get(r, row, "sequence");
    if (!integer(sequence, 1) || sequence.number <= previous ||
        sequence.number >= next.number) {
      return 0;
    }
    ZxValue identity = key(r, row);
    if (zx_get(r, seen, identity).type != ZX_VOID) {
      return 0;
    }
    previous = sequence.number;
    zx_set(r, seen, identity, zx_boolean(1));
  }
  return 1;
}

static ZxValue copy_outbox(ZxRuntime *r, ZxValue before, ZxValue next, ZxValue writes) {
  ZxValue names = zx_object_keys(r, before);
  ZxValue result = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < names.heap->length; i++) {
    ZxValue name = names.heap->items[i];
    zx_set(r, result, name, zx_get(r, before, name));
  }
  set(r, result, "next", next);
  set(r, result, "writes", writes);
  return result;
}

static ZxValue empty_outbox(ZxRuntime *r, ZxValue self, const ZxValue *args,
                            size_t count) {
  (void)self;
  (void)args;
  (void)count;
  ZxValue names[] = {zx_utf8(r, "version"), zx_utf8(r, "next"), zx_utf8(r, "writes")};
  ZxValue values[] = {zx_number(1), zx_number(1), zx_array(r, NULL, 0)};
  return zx_object(r, names, values, 3);
}

static ZxValue check_outbox(ZxRuntime *r, ZxValue self, const ZxValue *args,
                            size_t count) {
  (void)self;
  return zx_boolean(count && valid_outbox(r, args[0]));
}

static ZxValue pending_write(ZxRuntime *r, ZxValue write, double sequence) {
  ZxValue names[] = {zx_utf8(r, "sequence"), zx_utf8(r, "collection"), zx_utf8(r, "id"),
                     zx_utf8(r, "document")};
  ZxValue values[] = {zx_number(sequence), get(r, write, "collection"),
                      get(r, write, "id"), get(r, write, "document")};
  return zx_object(r, names, values, 4);
}

static ZxValue enqueue(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  if (count != 2 || !valid_outbox(r, args[0])) {
    return zx_void();
  }
  ZxValue before = args[0], changes = args[1];
  if (changes.type != ZX_ARRAY) {
    zx_error("sync.enqueue requires an array of writes");
  }
  if (!changes.heap->length) {
    return before;
  }
  ZxValue latest = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < changes.heap->length; i++) {
    ZxValue change = changes.heap->items[i];
    if (!valid_write(r, change)) {
      return zx_void();
    }
    zx_set(r, latest, key(r, change), zx_number((double)i));
  }
  ZxValue writes = zx_array(r, NULL, 0), existing = get(r, before, "writes");
  for (size_t i = 0; i < existing.heap->length; i++) {
    ZxValue write = existing.heap->items[i];
    if (zx_get(r, latest, key(r, write)).type == ZX_VOID) {
      append(r, writes, write);
    }
  }
  double next = get(r, before, "next").number;
  for (size_t i = 0; i < changes.heap->length; i++) {
    ZxValue change = changes.heap->items[i];
    if (zx_get(r, latest, key(r, change)).number != (double)i) {
      continue;
    }
    if (next >= MAX_SEQUENCE) {
      return zx_void();
    }
    append(r, writes, pending_write(r, change, next++));
  }
  return copy_outbox(r, before, zx_number(next), writes);
}

static ZxValue acknowledge(ZxRuntime *r, ZxValue self, const ZxValue *args,
                           size_t count) {
  (void)self;
  if (count != 2 || !valid_outbox(r, args[0])) {
    return zx_void();
  }
  ZxValue before = args[0], sequences = args[1], next = get(r, before, "next");
  if (sequences.type != ZX_ARRAY) {
    zx_error("sync.acknowledge requires an array of sequences");
  }
  ZxValue acknowledged = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < sequences.heap->length; i++) {
    ZxValue sequence = sequences.heap->items[i];
    if (!integer(sequence, 1) || sequence.number >= next.number) {
      return zx_void();
    }
    zx_set(r, acknowledged, zx_text(r, sequence), zx_boolean(1));
  }
  ZxValue writes = zx_array(r, NULL, 0), existing = get(r, before, "writes");
  for (size_t i = 0; i < existing.heap->length; i++) {
    ZxValue write = existing.heap->items[i];
    if (zx_get(r, acknowledged, zx_text(r, get(r, write, "sequence"))).type ==
        ZX_VOID) {
      append(r, writes, write);
    }
  }
  return writes.heap->length == existing.heap->length
             ? before
             : copy_outbox(r, before, next, writes);
}

static ZxValue remote_write(ZxRuntime *r, ZxValue row) {
  const char *fields[] = {"collection", "id", "updated_at", "deleted_at", "document"};
  ZxValue names[5], values[5];
  for (size_t i = 0; i < 5; i++) {
    names[i] = zx_utf8(r, fields[i]);
    values[i] = zx_get(r, row, names[i]);
  }
  return zx_object(r, names, values, 5);
}

static ZxValue inbox_progress(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t count) {
  (void)args;
  (void)count;
  ZxValue *state = self.heap->items[0].heap->items;
  ZxValue names[] = {zx_utf8(r, "since"), zx_utf8(r, "version"), zx_utf8(r, "cursor"),
                     zx_utf8(r, "complete"), zx_utf8(r, "count")};
  ZxValue values[] = {state[SINCE], state[VERSION], state[CURSOR], state[COMPLETE],
                      zx_number((double)state[ROWS].heap->length)};
  return zx_object(r, names, values, 5);
}

static ZxValue inbox_records(ZxRuntime *r, ZxValue self, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  ZxValue rows = self.heap->items[0].heap->items[ROWS];
  ZxValue copy = zx_array(r, NULL, 0);
  for (size_t i = 0; i < rows.heap->length; i++) {
    append(r, copy, remote_write(r, rows.heap->items[i]));
  }
  return copy;
}

static ZxValue inbox_stage(ZxRuntime *r, ZxValue self, const ZxValue *args,
                           size_t count) {
  ZxValue *state = self.heap->items[0].heap->items;
  ZxValue seen = state[CURSORS];
  if (count != 2 || args[1].type != ZX_OBJECT || state[COMPLETE].number ||
      !zx_binary(r, 6, args[0], state[CURSOR]).number) {
    return zx_boolean(0);
  }
  ZxValue page = args[1], version = get(r, page, "version"),
          cursor = get(r, page, "cursor"), rows = get(r, page, "records");
  if (!integer(version, 0) || version.number < state[VERSION].number ||
      cursor.type != ZX_STRING || zx_get(r, seen, cursor).type != ZX_VOID ||
      rows.type != ZX_ARRAY) {
    return zx_boolean(0);
  }
  for (size_t i = 0; i < rows.heap->length; i++) {
    ZxValue row = rows.heap->items[i];
    if (!valid_write(r, row) || !integer(get(r, row, "updated_at"), 0) ||
        !integer(get(r, row, "deleted_at"), 0)) {
      return zx_boolean(0);
    }
  }
  for (size_t i = 0; i < rows.heap->length; i++) {
    ZxValue row = rows.heap->items[i], identity = key(r, row);
    ZxValue position = zx_get(r, state[POSITIONS], identity);
    if (position.type == ZX_VOID) {
      position = zx_number((double)state[ROWS].heap->length);
      zx_set(r, state[POSITIONS], identity, position);
    }
    zx_set(r, state[ROWS], position, remote_write(r, row));
  }
  state[VERSION] = version;
  state[CURSOR] = cursor;
  state[COMPLETE] = zx_boolean(!nonempty(cursor));
  if (!state[COMPLETE].number) {
    zx_set(r, seen, cursor, zx_boolean(1));
  }
  return zx_boolean(1);
}

static ZxValue create_inbox(ZxRuntime *r, ZxValue self, const ZxValue *args,
                            size_t count) {
  (void)self;
  if (!count || !integer(args[0], 0)) {
    return zx_void();
  }
  ZxValue parts[] = {
      [SINCE] = args[0],
      [VERSION] = args[0],
      [CURSOR] = zx_utf8(r, ""),
      [COMPLETE] = zx_boolean(0),
      [ROWS] = zx_array(r, NULL, 0),
      [POSITIONS] = zx_object(r, NULL, NULL, 0),
      [CURSORS] = zx_object(r, NULL, NULL, 0),
  };
  ZxValue state = zx_array(r, parts, sizeof parts / sizeof *parts);
  ZxValue names[] = {zx_utf8(r, "progress"), zx_utf8(r, "records"),
                     zx_utf8(r, "stage")};
  ZxValue values[] = {zx_native_closure(r, inbox_progress, &state, 1),
                      zx_native_closure(r, inbox_records, &state, 1),
                      zx_native_closure(r, inbox_stage, &state, 1)};
  return zx_object(r, names, values, 3);
}

void zx_sync_register(ZxRuntime *r, void *host) {
  (void)host;
  zx_register_native(r, "sync.emptyOutbox", empty_outbox);
  zx_register_native(r, "sync.validOutbox", check_outbox);
  zx_register_native(r, "sync.enqueue", enqueue);
  zx_register_native(r, "sync.acknowledge", acknowledge);
  zx_register_native(r, "sync.createInbox", create_inbox);
}
