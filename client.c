#include <math.h>
#include <ziran_value.h>

#define MAX_SEQUENCE 9007199254740991.0

enum { SINCE, VERSION, CURSOR, COMPLETE, ROWS, POSITIONS, CURSORS };

static zx_value get(zx_value object, const char *name) {
  return zxv_get(object, zxv_string(name));
}

static void set(zx_value object, const char *name, zx_value value) {
  zxv_set(object, zxv_string(name), value);
}

static zx_value part(zx_value state, int index) {
  return zxv_get(state, zxv_number(index));
}

static void store(zx_value state, int index, zx_value value) {
  zxv_set(state, zxv_number(index), value);
}

static void append(zx_value array, zx_value value) {
  zxv_set(array, zxv_number(zxv_length(array)), value);
}

static int integer(zx_value value, double minimum) {
  if (!zxv_is_number(value)) {
    return 0;
  }
  double number = zxv_as_number(value);
  return number >= minimum && number <= MAX_SEQUENCE && floor(number) == number;
}

static int nonempty(zx_value value) {
  return zxv_is_string(value) && zxv_length(value) != 0;
}

static int object(zx_value value) {
  return !zxv_is_array(value) && !zxv_equal(value, zxv_null()) &&
         zxv_equal(zxv_typeof(value), zxv_string("object"));
}

static int valid_write(zx_value write) {
  return object(write) && nonempty(get(write, "collection")) &&
         nonempty(get(write, "id")) && zxv_is_string(get(write, "document"));
}

static zx_value key(zx_value write) {
  zx_value parts = zxv_array();
  append(parts, get(write, "collection"));
  append(parts, get(write, "id"));
  return zxv_json_stringify(parts);
}

static int valid_outbox(zx_value before) {
  if (!object(before)) {
    return 0;
  }
  zx_value version = get(before, "version"), next = get(before, "next"),
           writes = get(before, "writes");
  if (!zxv_is_number(version) || zxv_as_number(version) != 1 || !integer(next, 1) ||
      !zxv_is_array(writes)) {
    return 0;
  }
  zx_value seen = zxv_object();
  double previous = 0;
  for (int i = 0; i < zxv_length(writes); i++) {
    zx_value row = part(writes, i);
    if (!valid_write(row)) {
      return 0;
    }
    zx_value sequence = get(row, "sequence");
    if (!integer(sequence, 1) || zxv_as_number(sequence) <= previous ||
        zxv_as_number(sequence) >= zxv_as_number(next)) {
      return 0;
    }
    zx_value identity = key(row);
    if (!zxv_equal(zxv_get(seen, identity), zxv_undefined())) {
      return 0;
    }
    previous = zxv_as_number(sequence);
    zxv_set(seen, identity, zxv_boolean(1));
  }
  return 1;
}

static zx_value copy_outbox(zx_value before, zx_value next, zx_value writes) {
  zx_value names = zxv_keys(before), result = zxv_object();
  for (int i = 0; i < zxv_length(names); i++) {
    zx_value name = part(names, i);
    zxv_set(result, name, zxv_get(before, name));
  }
  set(result, "next", next);
  set(result, "writes", writes);
  return result;
}

zx_value zx_sync_empty_outbox(void) {
  zx_value result = zxv_object();
  set(result, "version", zxv_number(1));
  set(result, "next", zxv_number(1));
  set(result, "writes", zxv_array());
  return result;
}

zx_value zx_sync_valid_outbox(zx_value value) {
  return zxv_boolean(valid_outbox(value));
}

static zx_value pending_write(zx_value write, double sequence) {
  zx_value result = zxv_object();
  set(result, "sequence", zxv_number(sequence));
  set(result, "collection", get(write, "collection"));
  set(result, "id", get(write, "id"));
  set(result, "document", get(write, "document"));
  return result;
}

zx_value zx_sync_enqueue(zx_value before, zx_value changes) {
  if (!valid_outbox(before)) {
    return zxv_undefined();
  }
  if (!zxv_is_array(changes)) {
    zxv_throw(zxv_string("sync.enqueue requires an array of writes"));
  }
  if (!zxv_length(changes)) {
    return before;
  }
  zx_value latest = zxv_object();
  for (int i = 0; i < zxv_length(changes); i++) {
    zx_value change = part(changes, i);
    if (!valid_write(change)) {
      return zxv_undefined();
    }
    zxv_set(latest, key(change), zxv_number(i));
  }
  zx_value writes = zxv_array(), existing = get(before, "writes");
  for (int i = 0; i < zxv_length(existing); i++) {
    zx_value write = part(existing, i);
    if (zxv_equal(zxv_get(latest, key(write)), zxv_undefined())) {
      append(writes, write);
    }
  }
  double next = zxv_as_number(get(before, "next"));
  for (int i = 0; i < zxv_length(changes); i++) {
    zx_value change = part(changes, i);
    if (zxv_as_number(zxv_get(latest, key(change))) != i) {
      continue;
    }
    if (next >= MAX_SEQUENCE) {
      return zxv_undefined();
    }
    append(writes, pending_write(change, next++));
  }
  return copy_outbox(before, zxv_number(next), writes);
}

zx_value zx_sync_acknowledge(zx_value before, zx_value sequences) {
  if (!valid_outbox(before)) {
    return zxv_undefined();
  }
  zx_value next = get(before, "next");
  if (!zxv_is_array(sequences)) {
    zxv_throw(zxv_string("sync.acknowledge requires an array of sequences"));
  }
  zx_value acknowledged = zxv_object();
  for (int i = 0; i < zxv_length(sequences); i++) {
    zx_value sequence = part(sequences, i);
    if (!integer(sequence, 1) || zxv_as_number(sequence) >= zxv_as_number(next)) {
      return zxv_undefined();
    }
    zxv_set(acknowledged, zxv_to_string(sequence), zxv_boolean(1));
  }
  zx_value writes = zxv_array(), existing = get(before, "writes");
  for (int i = 0; i < zxv_length(existing); i++) {
    zx_value write = part(existing, i);
    if (zxv_equal(zxv_get(acknowledged, zxv_to_string(get(write, "sequence"))),
                  zxv_undefined())) {
      append(writes, write);
    }
  }
  return zxv_length(writes) == zxv_length(existing) ? before
                                                    : copy_outbox(before, next, writes);
}

static zx_value remote_write(zx_value row) {
  const char *fields[] = {"collection", "id", "updated_at", "deleted_at", "document"};
  zx_value result = zxv_object();
  for (int i = 0; i < 5; i++) {
    set(result, fields[i], get(row, fields[i]));
  }
  return result;
}

static zx_value inbox_progress(zx_value state, zx_value arguments) {
  (void)arguments;
  zx_value result = zxv_object();
  set(result, "since", part(state, SINCE));
  set(result, "version", part(state, VERSION));
  set(result, "cursor", part(state, CURSOR));
  set(result, "complete", part(state, COMPLETE));
  set(result, "count", zxv_number(zxv_length(part(state, ROWS))));
  return result;
}

static zx_value inbox_records(zx_value state, zx_value arguments) {
  (void)arguments;
  zx_value rows = part(state, ROWS), copy = zxv_array();
  for (int i = 0; i < zxv_length(rows); i++) {
    append(copy, remote_write(part(rows, i)));
  }
  return copy;
}

static zx_value inbox_stage(zx_value state, zx_value arguments) {
  zx_value request = part(arguments, 0), page = part(arguments, 1);
  zx_value seen = part(state, CURSORS);
  if (zxv_length(arguments) != 2 || !object(page) || zxv_truth(part(state, COMPLETE)) ||
      !zxv_equal(request, part(state, CURSOR))) {
    return zxv_boolean(0);
  }
  zx_value version = get(page, "version"), cursor = get(page, "cursor"),
           rows = get(page, "records");
  if (!integer(version, 0) ||
      zxv_as_number(version) < zxv_as_number(part(state, VERSION)) ||
      !zxv_is_string(cursor) || !zxv_equal(zxv_get(seen, cursor), zxv_undefined()) ||
      !zxv_is_array(rows)) {
    return zxv_boolean(0);
  }
  for (int i = 0; i < zxv_length(rows); i++) {
    zx_value row = part(rows, i);
    if (!valid_write(row) || !integer(get(row, "updated_at"), 0) ||
        !integer(get(row, "deleted_at"), 0)) {
      return zxv_boolean(0);
    }
  }
  zx_value staged = part(state, ROWS), positions = part(state, POSITIONS);
  for (int i = 0; i < zxv_length(rows); i++) {
    zx_value row = part(rows, i), identity = key(row);
    zx_value position = zxv_get(positions, identity);
    if (zxv_equal(position, zxv_undefined())) {
      position = zxv_number(zxv_length(staged));
      zxv_set(positions, identity, position);
    }
    zxv_set(staged, position, remote_write(row));
  }
  store(state, VERSION, version);
  store(state, CURSOR, cursor);
  store(state, COMPLETE, zxv_boolean(!nonempty(cursor)));
  if (!zxv_truth(part(state, COMPLETE))) {
    zxv_set(seen, cursor, zxv_boolean(1));
  }
  return zxv_boolean(1);
}

zx_value zx_sync_create_inbox(zx_value since) {
  if (!integer(since, 0)) {
    return zxv_undefined();
  }
  zx_value state = zxv_array();
  store(state, SINCE, since);
  store(state, VERSION, since);
  store(state, CURSOR, zxv_string(""));
  store(state, COMPLETE, zxv_boolean(0));
  store(state, ROWS, zxv_array());
  store(state, POSITIONS, zxv_object());
  store(state, CURSORS, zxv_object());
  zx_value result = zxv_object();
  set(result, "progress", zxv_bind(inbox_progress, state));
  set(result, "records", zxv_bind(inbox_records, state));
  set(result, "stage", zxv_bind(inbox_stage, state));
  return result;
}
