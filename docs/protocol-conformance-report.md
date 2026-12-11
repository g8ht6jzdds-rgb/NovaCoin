# NovaCoin protocol conformance report

**Candidate:** `4312ccfbd15efffbf340b7f831c1663d511ed4d7`
**Scope:** TASK025 initial vector corpus and test-only conformance target.  This
report does not resolve a disagreement or declare MAINNET readiness.

P2PKH corpus follow-up baseline: `33a448d25308161692ed1339689463a6a4e148b3`.
The scoped test/data/documentation delta adds six `signature_auth_*.ncpv`
records; the PR's exact head binds their manifest and replay assertions.

| Protocol feature | Evidence | Classification |
| --- | --- | --- |
| 1 Terminology | `docs/protocol.md` | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 2 Primitive serialization | `serialization_tests.cpp`; corpus grammar | IMPLEMENTED AND TESTED |
| 3 Hash/key/signature primitives | crypto/validation tests; hashing corpus | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 4 Addresses | `address_tests.cpp`; no fixed public address vector | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 5 Transactions | transaction tests; `transactions.ncpv` | IMPLEMENTED AND TESTED |
| 6 Inputs | validation tests | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 7 Outputs | transaction/validation tests | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 8 Signature authorization | validation tests; `sighash.ncpv`; six `signature_auth_*.ncpv` records replayed by `ProtocolConformance.SignatureAuthorizationCorpus`, with digest and push-boundary assertions | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 9 UTXO model | validation/UTXO tests | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 10 Coinbase | validation/monetary/network-parameter tests | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 11 Block format | block tests; `blocks.ncpv` | IMPLEMENTED AND TESTED |
| 12 Block hash | block/network-parameter tests | IMPLEMENTED AND TESTED |
| 13 Merkle tree | block tests; `merkle.ncpv` | IMPLEMENTED AND TESTED |
| 14 Proof of work | PoW tests; `target_pow.ncpv` | IMPLEMENTED AND TESTED |
| 15 Difficulty | PoW/network-parameter tests; 17 `difficulty_adjustment` records replayed through complete immutable TESTNET/REGTEST histories by `ProtocolConformance.DifficultyVectorsReplayImmutableNetworkHistories` | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 16 Timestamps | validation boundary tests | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 17 Monetary policy | monetary tests; `subsidy.ncpv` | IMPLEMENTED AND TESTED |
| 18 Block validation | validation tests | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 19 Chain selection | chainstate tests | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 20 Reorganizations | chainstate/reorg tests; long-run Gate 5 pending | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 21 Mempool policy | mempool tests | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 22 P2P protocol | p2p tests; parser fuzzing/gate evidence incomplete | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 23 Synchronization | sync tests | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 24 Network parameters | network-parameter tests | IMPLEMENTED AND TESTED for REGTEST/TESTNET; MAINNET is UNFINALIZED |
| 25 Genesis | exact REGTEST/TESTNET tests and `genesis.ncpv` | IMPLEMENTED AND TESTED for REGTEST/TESTNET; MAINNET is UNFINALIZED |
| 26 Protocol versioning | transaction/block version tests | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 27 Consensus upgrades | immutable-v0 policy only | SPECIFIED BUT NOT IMPLEMENTED |
| 28 Security invariants | dispersed unit tests; no complete assertion trace | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 29 Machine-readable vectors | `test/data/protocol/` | IMPLEMENTED BUT INSUFFICIENTLY TESTED |
| 30 Conformance suite | `nova.protocol_conformance` | IMPLEMENTED BUT INSUFFICIENTLY TESTED |

## Open limitations

- MAINNET values and genesis are **UNFINALIZED**; no conformance result applies
  to MAINNET.
- Address vectors remain absent. Scoped
  full P2PKH authorization is now present (valid, selector rejection, key-hash
  mismatch, digest mismatch, lower/upper push boundaries), but exhaustive
  signature/DER/key and multi-input coverage remains incomplete. Difficulty
  examples now cover TESTNET lower-clamp neighbors, the 1200/1201-second delay
  threshold after a complete accepted history, the upper clamp and powLimit
  cap, and REGTEST no-retargeting. TESTNET minimum-difficulty recovery remains
  IMPLEMENTED BUT INSUFFICIENTLY TESTED; one cap vector exercises a 257-bit
  quotient and expects powLimit saturation. Separate helper-level unit tests
  cover exact 256-bit quotients and rejection above that width, but other
  scaling-failure classification remains untested. No synthetic difficulty
  profile is used.
- Gate 1 remains **FAIL / NOT FROZEN** pending human/external freeze review;
  Gate 2 is incomplete. Existing CTest-registration and clang-tidy limitations
  remain limitations, not passes.
- Any future code/spec/vector contradiction MUST be added as `INCONSISTENT`.

Scoped additional evidence: reconstructed transaction-context sighash records,
compact-target rejection/limit records, pure block-work arithmetic and inclusive
PoW comparison are replayed by `ProtocolConformance.PureConsensusVectorTriads`.
These expand sections 8/14/19 evidence only; their API-domain and schema limits
are documented in `test/data/protocol/FORMAT.md`. Existing feature classifications
remain conservative: no difficulty-adjustment/recovery or full authorization,
UTXO, failure-model or freeze completeness is claimed.

## CFD01–CFD15 / CFP01 approved clarification follow-up

Baseline `0ecaec5ef299859cb76e90060cf17798aba6f711`; see
[the decision-to-assertion trace](consensus-decision-coverage.md) for exact
positive, negative and boundary bindings and explicit missing evidence.
The original candidate references above are historical, not this follow-up's
tested-head identity. No existing corpus hash or production behavior changes.

Retarget exceptional-case proof, exhaustive recovery-history coverage,
unconditional failure atomicity and every-caller sentinel safety remain open.
The earlier Synchronizer no-retarget alignment gap is resolved for the tested
validated/pending-parent paths; it is not waived by ordinary REGTEST outcomes
and does not establish complete difficulty coverage. Gate 1 remains FAIL / NOT
FROZEN, Gate 2 incomplete. Historical failures and unavailable checks are not
converted to passes.

## Current clarification evidence bindings

The documentation-only binding batch starts at
`1b83e00f0e49a8703d0a6fef1291ccc538ca732e`; earlier revision references remain
historical. [Machine-readable bindings](consensus-evidence-bindings.json) cover
CFD01–CFD06, CFD10, CFD15 and CFP01 using existing assertion bodies and vector
bytes. Each case identifies its exact protocol token, source/test file hash and
location, role and remaining gap. No new NCPV1 records or result vocabulary
are added; PR44 pure vectors remain separate until merged and validated.

The checker rejects stale references, modified bound bytes and malformed records.
It does not establish assertion adequacy, decoder allocation ordering, complete
triads, independent review or freeze acceptance. CFD07 scaling-failure
classification, CFD09 exhaustive ancestry/recovery coverage, CFD12 atomicity
and CFD13 caller safety remain open. CFD14's former no-retarget alignment gap
is closed for tested paths only. Gate 1 **FAIL / NOT FROZEN**, Gate 2
incomplete, MAINNET locked.

## Scoped signature triad follow-up

Base `1b83e00f0e49a8703d0a6fef1291ccc538ca732e`: eight additive public-fixture
records cover invalid key prefix, DER tag, trailing authorization, adjacent push
lengths, unsupported referenced lock and amount equality/insufficiency. The
original fourteen corpus files remain byte-identical. Exact clause-to-triad and
named assertion bindings are in `consensus-coverage.md`; record grammar and
single-fault mutations are in `test/data/protocol/FORMAT.md`.

The conformance harness checks the independently serialized golden preimage and
the unchanged digest of amount-only synthetic UTXO contexts, plus exact fees and
non-mutation of both controlled coins. These assertions do not prove alternative
valid chain histories or block/reorg atomicity. Historical IMPLEMENTED AND TESTED
family labels above remain scoped historical evidence, not complete current
Gate 2 certificates. This follow-up adds no normative rule or production change.

Maximum-valid DER71/push72, complete key/DER/multi-input cases, full difficulty
histories, recovery discrimination, scaling failure classification, exhaustive
ancestry handling, sentinel callers and unconditional atomicity remain
incomplete. The former Synchronizer no-retarget alignment gap is resolved for
tested paths only. Gate 1 is FAIL / NOT FROZEN; Gate 2 incomplete; MAINNET locked.
Actual exact-head checks, failures and unavailable-tool/platform limitations
belong in the accompanying external evidence packet, not presumed passes here.

## TASK022 difficulty-vector follow-up

The seventeen additive `difficulty_adjustment` records in `test/data/protocol/`
are bound to actual immutable TESTNET/REGTEST parameters and replayed using complete
validated TESTNET ancestry through `ChainState::AcceptBlock`. Three TESTNET
retarget records expose elapsed times 302399, 302400 and 302401 seconds; four
records cover expected-bits acceptance/rejection at the 1200/1201-second delay
threshold after an accepted retarget; seven cover the upper clamp one second
below, exactly at, and one second above four timespans, both neighboring
wrong-bits rejections, the powLimit cap, and its wrong-bits rejection;
two records cover REGTEST's actual no-retargeting profile. One record rejects
incorrect retarget bits at the exact lower-clamp boundary. The vector format
documents integer intermediate fields and independent oracle provenance.

This is scoped partial evidence only. The production source change moves the
existing scaling helper into private ChainState scope for a BUILD_TESTING-gated
friend test seam; its arithmetic and production behavior, parameters, genesis,
and network behavior do not change. The upper-clamp history includes one recovery
segment to reach a lower starting target under immutable TESTNET, but recovery
traversal remains insufficiently evidenced. The cap vector exercises one
257-bit quotient and expects the powLimit result. Separate unit assertions call
the existing private `ChainState::ScaleTarget` through a BUILD_TESTING-gated
friend seam and verify exact results for `2^256-2` and `2^256-1`, plus rejection
of `2^256`. This closes the helper's exact 256-bit representability boundary;
classification of other scaling failures and their production caller contexts
remain insufficiently tested. REGTEST's
powLimit result does not discriminate inheritance from a constant powLimit
shortcut. Gate 1 remains FAIL / NOT FROZEN, Gate 2 remains incomplete, and
MAINNET remains locked.
