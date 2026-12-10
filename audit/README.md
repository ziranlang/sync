# Sync source review

Reviewed the C inbox and outbox in `f8b4662`, their registration descriptor,
and the thin typed entries in `7cae7a1` on December 9, 2026. This review
covers staging, replacement and acknowledgement. Callers supply the storage
transaction, quotas, authentication and authorization for remote records and
acknowledgements.

The outbox validates positive monotonic sequence values and pending write
identities. Replacing a queued identity allocates a fresh sequence, so an
acknowledgement for the replaced write leaves the replacement pending. Sequence
keys use the decimal representation of validated safe integers. Record keys
encode a collection and ID as a two-element JSON array. The inbox validates
every row before applying a page, rejects a repeated cursor or decreasing
version, and copies staged rows when returning them. The runtime traces the
inbox state through its closures. The caller commits records and the completed
cursor together.

The generic staging APIs accept arbitrarily many records and unbounded
collection, record ID or document strings. The outbox also retains references
to unchanged pending entries across its returned objects. Ownership and input
limits are caller responsibilities and deserve explicit integration checks for
untrusted sync sources. No cryptographic transformations run in this module.

Open findings and exact coverage are in [report.json](report.json).

The manifest follow-up at `fd3bcc21c403` verified the description edit.
All other manifest fields and reviewed source fingerprints matched.
