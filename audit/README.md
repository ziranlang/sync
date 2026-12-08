# Sync source review

Reviewed `inbox.ts`, `outbox.ts` and their package interfaces on December 8,
2026. This internal source review covers staging, replacement and acknowledgement
logic. Callers supply the storage transaction, quotas, authentication and
authorization for the remote records and acknowledgements they pass to sync.

The outbox validates positive monotonic sequence values and pending write
identities. Replacing a queued identity allocates a fresh sequence, so an
acknowledgement for the replaced write leaves the replacement pending. Stored
and acknowledged sequence identities use a prefix and records key their
composite identity through JSON encoding. The inbox validates page shape and
cursor advancement before accepting a page and checks sequence progression across
the staged writes. The caller commits the resulting writes and cursor together.

The generic staging APIs accept arbitrarily many records and unbounded
collection, record ID or document strings. The outbox also retains references
to unchanged pending entries across its returned objects. Ownership and input
limits are caller responsibilities and deserve explicit integration checks for
untrusted sync sources. No cryptographic transformations run in this module.

Open findings and exact coverage are in [report.json](report.json).
