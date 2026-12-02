# Registered Host facilities

A serviced execution can handle a declared service and publish an immutable, revisioned result. Consumers open a route through the existing service key. Reads run on the Host owner and obtain independent acquisitions. Providers handle routed commands on their own executions.

## Declaration and startup

Export a version-1 `SServiceProviderV1` whose immutable `SDeclaredService` array lives under the module binding. Each entry pairs a service number/version with an explicit dispatch mode. For example, the following module handles contract 7 on its coordinator and contract 9 on a registered endpoint.

```cpp
static constexpr modules::SDeclaredService contracts[]{
    { { 7u, 1u }, modules::EServiceDispatch::coordinator },
    { { 9u, 1u }, modules::EServiceDispatch::registered_facility }
};
```

The export checks the supplied capacity and writes the entire current advertisement, including its size, version and declaration stride. Host validates these before interpreting any entry. Zero dispatch, unknown dispatch, duplicate numbers, zero number/version and more than 16 declarations are invalid. Existing Platform window and Input declarations select coordinator dispatch.

During startup the serviced execution submits a `FacilityRegisterRequest` to Host through its own `CCommunication`. Specify the declared number and version, supported current-data kind and initial status. The count covers at most 20 status bytes. Zero all unused bytes. `schema::ESchemaOutput::none` declares a request facility without current data. The two data-bearing kinds are immutable Host schema documents and runtime data blocks. Their byte view includes the complete output and its original alignment.

Keep the token from the successful correlated result. Finish startup and report ready. Host issues `FacilityActivated` after registration, worker readiness and module readiness. A missing or withdrawn registration makes the facility unavailable. Registering the same key again returns `occupied`, including while its withdrawal is retiring. Old routes carry the original registration identity and become stale.

## Publication and reads

Use the structures in [facility_messages.hpp](../../framework/services/facility_messages.hpp). Requests carry a nonzero endpoint-scoped request ID and a nonnegative envelope correlation slot. Check the reply type, slot, ID, layout and status. Set the default size/version markers when constructing records.

1. Obtain an immutable Host source acquisition on the publishing endpoint. Schema processing already grants one with its successful result. Keep the producer's acquisition alive through the publication outcome.
2. Create the owning record with `threading::make_owner_message<services::FacilityPublishRequest>(slot)`. Fill in request ID, registration, expected revision, source acquisition and status. An all-zero eligible-time anchor omits the deadline. When supplying one, retain the original anchor across processing and retries. An expired or invalid anchor rejects publication.
3. Submit the owner to the Host destination. On definitive transport `busy`, retain the same envelope and retry on capacity. Once accepted, await the terminal result. Host retires the transferred envelope before replying. A wake failure after publication follows the existing endpoint failure protocol.
4. A successful publication replaces current bytes and status together and returns the resulting revision. Zero means there has been no publication. The 64-bit counter skips zero. `revision_conflict` reports the actual revision. A status-only request checks the expected revision and preserves it on success. Serialize these two mutation types until their results arrive. POD and owning ingress have independent ordering.
5. Release the source acquisition and dispose its asset handle using the ordinary asset service. Current retention is a lease on the backing. After source disposal, subsequent facility reads still work.

Open using `OpenServiceRequest` with the provider module, service number and version. Send `FacilityReadRequest` on the resulting route. `status_only` returns availability and a copied revision/status observation. `current_data` returns `not_ready` before the first publication. On successful data reads, validate `SFacilitySnapshotV1::size`, version, expected kind and provider installation. The returned `SFacilityGrant` already protects this descriptor and its full byte view. Each read freezes the current status for that acquisition. End all uses of the descriptor and bytes before submitting `AssetReleaseRequest`. Replacement and module retirement can proceed while readers retain older revisions.

## Routed snapshot completion

Set `ServiceRequest::flags` to `services::k_snapshot_on_success` when the caller needs the exact successful publication. Host reserves an operation, terminal reply credit and potential consumer acquisition before sending a `ServiceCommand` to the registered endpoint. The provider interprets the opcode. Complete an unsuccessful operation with a normal failed `CompleteServiceRequest`. For success, set the publication record's `operation` to the Host-issued `ServiceCommand::operation`. Leave it zero for unsolicited publication.

Host authenticates the exact endpoint, registration and operation. It obtains the candidate backing lease and binds the reserved grant to the candidate's frozen descriptor before committing either result. The ordinary completed `ServiceReply` carries an `SFacilityGrant` in its payload. Check its exact payload size and copy it with `std::memcpy`. A later publication can advance current before the earlier reply reaches the consumer. The earlier grant still identifies its own revision.

A consumer may send `CancelServiceRequest` or depart while waiting. The endpoint receives the existing `ServiceRequestCancelled` notification for work already dispatched. Providers choose the cancellation policy of their own operations. For a refresh that outlives its requester, observe abandonment before admitting master work. Once admitted, the provider can finish and publish through the same operation. The publication result reports `abandoned` when cancellation won, `committed` when it secured the consumer reply, and `none` for an unsolicited publication. A committed result awaits delivery under backpressure. A consumer cancelling after commitment drains and releases that result. A failed publication leaves the operation available for an appropriate retry or a failed completion.

## Limits and retirement

| Resource | Host behaviour |
| --- | --- |
| Registrations | 64 total, 16 per module, including retiring records. Each key has one handling endpoint and at most one current publication. |
| Mutation and withdrawal | One publication/status mutation through retained result delivery. One withdrawal slot belongs to each registration. Withdrawal closes discovery, reads and new commands immediately when admitted, even under output pressure. |
| Snapshot acquisitions | 256 total across private routed reservations and exposed acquisitions, including historical revisions. Producer source acquisitions use the ordinary asset service. |
| Routed services | The existing 64 routes and 256 operations are shared with other services. Capacity returns `busy`. The maximum published output size is 16 MiB. |

Withdrawal settles registration-bound work and borrows, retains its terminal result under pressure and drops the current lease. The provider continues servicing cancellation and completion. Detached consumer results contain Host storage. The backing is reclaimed on conditioning after its last reference, using file I/O as the combined worker when configured with one Host worker. Explicit release or the existing endpoint, queue and batch quiescence proofs retire exposed acquisitions. An undelivered routed grant can be discarded privately. A deadline establishes expiry only.

Registration tokens and publication revisions use exact identity and equality checks. Zero is skipped at wrap. The operating assumption is that colliding references have retired before a full 64-bit cycle. The schema service and the independent Platform report checkpoint keep their own contracts.

[Implementation validation](host_facilities_validation.md) · [Reviewed facility design](platform_report.md) · [Schema service ownership](../schema/host-schema-processing.md)
