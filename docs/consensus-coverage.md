# Consensus rule coverage matrix

Evidence inventory, NOT completeness proof. Named tests contain multiple vectors;
review assertions rather than names. Paths are under src/. `NONE` identifies
missing dedicated coverage and blocks Gate 2. No case is skipped to obtain PASS.

| Rule | Implementation location | Positive test | Negative test | Boundary test |
| --- | --- | --- | --- | --- |
| C01 Fixed endian fields | primitives/serialization.cpp | `SerializationScalars.UsesExplicitLittleEndianEncoding` | `SerializationMalformed.RejectsTruncationNoncanonicalLengthsBoundsAndTrailingBytes` | `SerializationScalars.UsesExplicitLittleEndianEncoding` |
| C02 Minimal CompactSize/count/length | primitives/serialization.cpp | `SerializationCompactSize.UsesShortestCanonicalEncoding` | `SerializationMalformed.RejectsTruncationNoncanonicalLengthsBoundsAndTrailingBytes` | `SerializationCompactSize.CoversEveryWireWidthAndCallerBoundary` |
| C03 Canonical transaction bytes/IDs/trailing data | primitives/transaction.cpp | `TransactionSerialization.HasCanonicalByteLayoutAndStableTxId` | `TransactionParsing.RejectsMalformedAndNoncanonicalEncodings` | `TransactionStructure.RejectsLimitsAndOversizeProperties` |
| C04 Input/output bounds and uniqueness | primitives/transaction.cpp | `TransactionStructure.AcceptsAValidCoinbaseShapedTransaction` | `TransactionStructure.RejectsInvalidIndependentProperties` | `TransactionStructure.RejectsLimitsAndOversizeProperties` |
| C05 UTXO existence/double spend | chain/validation.cpp; chain/utxo.cpp | `BlockValidation.AllowsOrderedRegularDependenciesAndRejectsForwardReferences` | `BlockValidation.RejectsMissingUtxoBeforeSignatureChecking` | `UTXOApply.RejectsStagedAdditionCollisionAndRecoversDistinctOutputs` |
| C06 Signed value conservation and fees | chain/validation.cpp | `MainnetMoneyConservation.SignedTransactionsCannotCreateOneAtomicUnit` | `MainnetMoneyConservation.SignedTransactionsCannotCreateOneAtomicUnit` | `MainnetMoneyConservation.SignedTransactionsCannotCreateOneAtomicUnit` |
| C07 Coinbase maturity | chain/validation.cpp | `MainnetConsensusBoundary.CoinbaseMaturityAtThresholdAndAdjacentHeights` | `BlockValidation.RejectsImmatureCoinbaseAndInsufficientInputs` | `MainnetConsensusBoundary.CoinbaseMaturityAtThresholdAndAdjacentHeights` |
| C08 Coinbase placement/count/size/height | primitives/block.cpp; chain/validation.cpp | `BlockStructure.SerializesParsesAndHashesCanonicalBlocks` | `BlockStructure.RejectsInvalidCoinbaseMerkleDuplicateAndSizeRules` | `MainnetConsensusBoundary.AcceptsMinimalOrdinaryCoinbaseHeightEncodings` |
| C09 Halving/final atomic era/zero | consensus/monetary.cpp | `MonetarySubsidy.HasExactIntegerValuesAcrossHalvingBoundaries` | `MonetaryParameters.RejectsInvalidIntervalsConstantsAndExcessIssuance` | `MonetarySubsidy.HasExactIntegerValuesAcrossHalvingBoundaries` |
| C10 Theoretical supply and genesis allocation | consensus/monetary.cpp; consensus/network_params.cpp | `MonetaryIssuance.TestnetCreatorAllocationAndScheduledIssuanceFitTheSupplyCap` | `NetworkParams.RejectsGenesisAllocationThatExceedsTheSupplyCap` | `MainnetReadiness.IssuanceChecksRejectOverflowAndOneUnitExcessReward` |
| C11 Reward/fee/amount overflow | consensus/monetary.cpp | `MonetaryCoinbaseReward.PermitsAtMostSubsidyPlusValidatedFees` | `MonetaryCoinbaseReward.RejectsInflationAndMalformedMonetaryInputs` | `MainnetReadiness.IssuanceChecksRejectOverflowAndOneUnitExcessReward` |
| C12 Merkle ordering/odd duplication/duplicate IDs | primitives/block.cpp | `BlockMerkle.DeterministicVectorsForOneTwoThreeAndOddCounts` | `BlockMerkle.ChangesForChangedTransactionAndOrdering` | `BlockStructure.RejectsInvalidCoinbaseMerkleDuplicateAndSizeRules` |
| C13 Header/block size and parent | primitives/block.cpp; chain/validation.cpp | `BlockStructure.SerializesParsesAndHashesCanonicalBlocks` | `BlockValidation.RejectsPreviousBlockMismatchBeforeStateMutation` | `BlockStructure.RejectsInvalidCoinbaseMerkleDuplicateAndSizeRules` |
| C14 Key/DER/low-S/ECDSA | crypto/keys.cpp; chain/validation.cpp | `CryptoSignatures.DeterministicSignAndVerify` | `CryptoParsing.RejectsMalformedKeysAndSignatures` | `CryptoParsing.RejectsMalformedKeysAndSignatures` |
| C15 P2PKH supported spends/SIGHASH_ALL | chain/validation.cpp | `BlockValidation.ConnectsAndDisconnectsOneSignedBlockAtomically` | `BlockValidation.RejectsUnsupportedReferencedLockingScriptWithoutMutation` | `SignatureHash.HasFixedPreimageAndDigestVector` |
| C16 Locktime/sequence | chain/validation.cpp | `MainnetConsensusBoundary.LocktimeHeightAndTimeEqualityAndSequenceOverride` | `BlockValidation.RejectsTimestampCoinbaseHeightAndNonfinalTransactions` | `MainnetConsensusBoundary.LocktimeHeightAndTimeEqualityAndSequenceOverride` |
| C17 Compact target canonicality/limit | consensus/pow.cpp | `PowCompactTarget.DecodesAndEncodesCanonicalTargets` | `PowCompactTarget.RejectsMalformedAndNonCanonicalEncodings` | `PowCompactTarget.HandlesBoundaryMantissasWithoutOutOfRangeAccess` |
| C18 Inclusive little-endian PoW | consensus/pow.cpp | `PowValidation.UsesAnInclusiveLittleEndianHashComparison` | `BlockValidation.RejectsProofOfWorkFailures` | `PowValidation.UsesAnInclusiveLittleEndianHashComparison` |
| C19 Retarget/clamps/min-difficulty/rounding | chain/chainstate.cpp | `SyncProgress.RetargetWalkSpansValidatedAndPendingMetadata` | `MainnetConsensusBoundary.RetargetLowerClampAndPowLimitUseValidatedAncestors` | `ChainStateDifficulty.NoRetargetingInheritsParentExpectedBits`; `ChainStateDifficultyScaling.AcceptsExactMaximumMinusOneQuotient`; `ChainStateDifficultyScaling.AcceptsExactMaximumQuotient`; `ChainStateDifficultyScaling.RejectsExactMaximumPlusOneQuotient` |
| C20 MTP/future clock | chain/chainstate.cpp; chain/validation.cpp | `ChainStateSelection.ExtendsAStraightChainByCumulativeWork` | `ChainStateSecurity.RejectsFarFutureHeadersWithoutChangingTheActiveTip` | `MainnetConsensusBoundary.CoversLowerEvenMedianAndFutureBoundaries` |
| C21 Work/cumulative selection | consensus/pow.cpp; chain/chainstate.cpp | `PowWork.CalculatesExactWorkWithoutFloatingPoint` | `ChainStateSelection.RejectsInvalidCompetingBlocksWithoutChangingActiveState` | `ChainWork.AccumulatesExactRegtestPowLimitWork` |
| C22 Equal-work tie and Uint512 overflow | chain/chainstate.cpp | `MainnetConsensusBoundary.EqualWorkTieDoesNotDependOnArrivalOrder` | `MainnetConsensusBoundary.ChainworkOverflowLeavesTheAccumulatorUnchanged` | `MainnetConsensusBoundary.ChainworkOverflowLeavesTheAccumulatorUnchanged` |
| C23 Atomic rollback/deep reorg | chain/chainstate.cpp; chain/utxo.cpp | `MainnetReadiness.ReorganizationsCheckEveryActiveCoinAtDepthsOneTenAndHundred`; `MainnetReadiness.ReorganizationsPreserveSignedSpendStateAcrossRepeatedSwitchesAtDepthsOneTenAndHundred` | `ChainStateSelection.RejectsInvalidCompetingBlocksWithoutChangingActiveState`; `MainnetReadiness.ReorganizationsPreserveSignedSpendStateAcrossRepeatedSwitchesAtDepthsOneTenAndHundred` | `MainnetReadiness.ReorganizationsCheckEveryActiveCoinAtDepthsOneTenAndHundred`; `MainnetReadiness.ReorganizationsPreserveSignedSpendStateAcrossRepeatedSwitchesAtDepthsOneTenAndHundred` |
| C24 Exact network/genesis commitment | consensus/network_params.cpp | `NetworkParams.CommitsExactTestnetGenesisSerializationEvidence` | `NetworkParams.RejectsAnyTestnetGenesisMutation` | `NetworkParams.RejectsAlteredEnabledNetworkParameters` |
| C25 Immutable-v0 version policy | primitives/block.cpp; primitives/transaction.cpp; net/p2p.cpp | `VersionPolicy.SerializedVersionsDoNotSelectConsensusRules` | NONE: no alternate rule exists to activate | `VersionPolicy.HeaderVersionsDoNotSelectConsensusRules`; `VersionPolicy.TransportVersionsAboveTheMinimumDoNotSelectConsensusRules` |

PR #71 adds signed-spend coverage to C23 at depths 1, 10, and 100. Its test
builds three successively longer competing branches and measures each switch's
actual disconnected suffix from the before/after active-index paths. It asserts
exact disconnect depths of 1/2, 10/11, and 100/101 blocks, then reconstructs the
active UTXO projection after each accepted block. It checks tip, height,
cumulative work, and displaced/winning outputs; an invalid overpaying extension
must leave that projection unchanged.
The wallet observer test also rebuilds confirmed wallet state after every
accepted block across those competing branches, each of which contains a
wallet-signed spend of the synthetic anchor output. It compares wallet outpoints,
values, scripts, heights, coinbase flags, and balance with an independent replay,
including after a rejected overpaying candidate. These are in-memory synthetic
fixtures; they do not establish durable wallet persistence or storage recovery.
The invalid competing-branch case is rejected during block admission before a
reorganization starts: its overpaying child would give an already indexed
inactive branch more cumulative work, but the invalid candidate must not be
indexed or change the active state. This does not substitute for the separately
fault-injected disconnect/connect/restore tests in `ChainStateAtomicity.*`.

## Stable clause-to-triad trace

This cross-reference maps the current normative clause ledger to the named
evidence inventory. `TRIAD-NAMED` means the table names accepted, rejected, and
boundary evidence; it does **not** establish that the assertion bodies are
exhaustive. `PARTIAL` means that at least one of those cases is still combined,
implicit, or not named. `PROCESS`, `GATE5`, `GATE6`, and `GATE8` are deliberately
outside a unit-test-only Gate 2 claim.

| Ledger clause | Current trace | Gate 2 status |
| --- | --- | --- |
| NCV0-001 | `ExplorerIndexTests.*`, `ExplorerHttp*` | PARTIAL boundary evidence |
| NCV0-002 | `ExplorerIndexTests.ReadsCopiedSnapshotFromNovacoindWithoutMutation` | PARTIAL boundary evidence |
| NCV0-003 | `BlockValidation.*` | PARTIAL route-equivalence evidence |
| NCV0-004 | `Monetary*`, `PowWork.*` | PARTIAL; no-floating-point policy is separately checked |
| NCV0-005 | C01/C02 `Serialization*` | TRIAD-NAMED |
| NCV0-006 | dependency/audit records | PROCESS |
| NCV0-007 | `NetworkParams.*` | PARTIAL parameter-binding evidence |
| NCV0-008 | `MAINNET_CHECKLIST.md` | PROCESS |
| NCV0-009 | `MainnetLock.*`, `NetworkParams.*` | activation-lock evidence, not Gate 2 completion |
| NCV0-010 | `NetworkSelection.*` | activation policy, not Gate 2 completion |
| NCV0-011 | C04 `TransactionStructure.*` | TRIAD-NAMED |
| NCV0-012 | C08 `BlockStructure.*`, `MainnetConsensusBoundary.*` | TRIAD-NAMED |
| NCV0-013 | C05 `BlockValidation.AllowsOrderedRegularDependenciesAndRejectsForwardReferences` | PARTIAL combined vector |
| NCV0-014 | C05 `BlockValidation.*Duplicate*`, `UTXOApply.*` | PARTIAL subcase trace |
| NCV0-015 | C07 maturity vectors | TRIAD-NAMED |
| NCV0-016 | C06 `MainnetMoneyConservation.*` | PARTIAL combined vector |
| NCV0-017 | C15 P2PKH/signature vectors | PARTIAL template subcase trace |
| NCV0-018 | C16 locktime/sequence vectors | TRIAD-NAMED |
| NCV0-019 | C13 block/parent vectors | PARTIAL coinbase-bounds trace |
| NCV0-020 | C12 merkle vectors | TRIAD-NAMED |
| NCV0-021 | C11 coinbase-reward vectors | TRIAD-NAMED |
| NCV0-022 | C14/C15 crypto and signature-hash vectors | PARTIAL script/crypto subcase trace |
| NCV0-023 | C19 `ChainStateDifficultyScaling.*`, `ChainStateDifficulty.NoRetargetingInheritsParentExpectedBits`, `SyncProgress.NoRetargetingInheritsValidatedAndPendingParentBits`, and missing/self-linked TESTNET ancestry assertions | PARTIAL: exact quotient-width, no-retarget inheritance and unavailable-context assertions are tested; full difficulty-history/recovery triads and exhaustive adapter equivalence remain incomplete |
| NCV0-024 | C19 `NetworkParams.*`; `NetworkParams.RejectsZeroAndInconsistentDifficultyTimingParameters` | TRIAD-NAMED timing preconditions |
| NCV0-025 | C20 MTP/future-time vectors | TRIAD-NAMED |
| NCV0-026 | `ChainStateSecurity.RejectsFarFutureHeadersWithoutChangingTheActiveTip` | PARTIAL local-time overflow trace |
| NCV0-027 | `MainnetReadiness.Reorganizations*` | GATE5 implementation-dependent |
| NCV0-028 | `BlockJournalTest.*`, `InitializationJournalTest.*` | GATE6 implementation-dependent |
| NCV0-029 | `ChainStateSelection.*`, `Explorer*` | PARTIAL inactive-observer trace |
| NCV0-030 | `SerializationMalformed.*`, `P2P*` | PARTIAL; parser inventory and fuzz remain Gate 7/8 |
| NCV0-031 | `BlockValidation.*WithoutMutation` | PARTIAL rejection-family matrix |
| NCV0-032 | `NetworkInitialization.*`, `SyncProgress.*` | PARTIAL transport-route evidence |
| NCV0-033 | `Wallet*` | PARTIAL non-consensus boundary evidence |
| NCV0-034 | `RpcIntegration.*` | PARTIAL non-consensus boundary evidence |
| NCV0-035 | this matrix | INCOMPLETE until every applicable row has a reviewed triad |
| NCV0-036 | `fuzz/` evidence | GATE8 |
| NCV0-037 | `NetworkSelection.*`, `MainnetLock.*` | activation policy, not Gate 2 completion |
| NCV0-038 | `MainnetLock.*` | activation-lock evidence, not Gate 2 completion |
| NCV0-039 | C25 `VersionPolicy.*` | PARTIAL property-negative trace; no alternate rule is invented |
| NCV0-040 | owner and external-review records | PROCESS |

Broad stand-ins and NONE cells MUST NOT be called exhaustive rule coverage.
Existing retarget/script/time tests elsewhere must be mapped by actual assertions
before claiming missing coverage is closed. Reference checks verify named tests
and implementation-file existence, not assertion adequacy or rule completeness.
The new deep reorg fixture verifies exact selected coins/count after every block
and invariant state on invalid extension. The wallet observer independently
replays branch-specific signed spends at each tested depth. The fixtures remain
bounded synthetic REGTEST evidence and do not establish durable recovery or
exhaustive behavior for every possible dependency graph. No consensus behavior
changed.

## Scoped P2PKH corpus evidence (not Gate 2 completion)

P2PKH corpus follow-up on `33a448d25308161692ed1339689463a6a4e148b3`:
`ProtocolConformance.SignatureAuthorizationCorpus` replays six manifest-bound
`signature_auth_*.ncpv` records: acceptance, wrong selector, key-hash mismatch,
changed signed output, and signature-push lengths 9/73. Each validation checks
the controlled UTXO view is unchanged. `SignatureAuthorizationCorpusBindsReviewedDigest`
binds the accepted digest and unchanged-signature/different-digest rejection;
`SignatureAuthorizationCorpusPushBoundaries` distinguishes length admission
from strict-DER/low-S and cryptographic validity. See the per-file inventory in
`test/data/protocol/FORMAT.md`. C15, NCV0-017 and NCV0-022 remain PARTIAL;
these records do not claim exhaustive script, DER, key or multi-input coverage.
Gate 1 remains FAIL / NOT FROZEN, Gate 2 incomplete. TESTNET recovery coverage
remains insufficient under the accepted immutable-profile limitation.

## Gate 1 evidence companion (not Gate 2 completion)

`docs/consensus-clause-ledger.md` assigns stable IDs to normative clauses and
rejection families. `nova-freeze-corpus --regtest-testnet` is a diagnostic-only
stdout emitter for canonical compiled REGTEST/TESTNET parameters and the D1–D7
vector identifiers. Its exact-byte, malformed-manifest, repeat-generation, and
working-directory side-effect checks support Gate 1 traceability only. They do
not fill `NONE` cells, establish exhaustive Gate 2 coverage, freeze the
protocol, or authorize a network.

### Pure-API vector follow-up (Gate 2 remains incomplete)

`ProtocolConformance.PureConsensusVectorTriads` replays eighteen canonical
records for reconstructed SIGHASH_ALL context, REGTEST-bound compact-target
decoding, block-work arithmetic and inclusive little-endian PoW comparison.
`PureVectorSchemaAndExpectedResultsFailClosed` rejects missing/unknown fields,
unsupported labels, malformed expectations and overflowing numeric conversions.
Each family has positive, negative and boundary examples. See
`test/data/protocol/FORMAT.md` for the exact per-kind schema and domain limits.
No signature generation or production changes are introduced. This does not
close missing difficulty calculations/recovery, exhaustive signatures, full
UTXO/reorg/failure-model evidence or human freeze acceptance.

## CFD01–CFD15 / CFP01 approved clarification follow-up

Baseline `0ecaec5ef299859cb76e90060cf17798aba6f711`; see
[the decision-to-assertion trace](consensus-decision-coverage.md) for exact
positive, negative and boundary bindings and explicit missing evidence.
The original candidate references above are historical, not this follow-up's
tested-head identity. No existing corpus hash or production behavior changes.

Retarget exceptional-case proof, recovery adapter equivalence, unconditional
failure atomicity, every-caller sentinel safety and Synchronizer no-retarget
alignment remain open. The latter is a known conformance gap, not waived by
ordinary REGTEST outcomes. Gate 1 remains FAIL / NOT FROZEN, Gate 2 incomplete.
Historical failures and unavailable checks are not converted to passes.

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
classification, CFD09 ancestry, CFD12 atomicity, CFD13 caller safety and CFD14
Synchronizer alignment remain open. Gate 1 **FAIL / NOT FROZEN**, Gate 2
incomplete, MAINNET locked.

## Scoped public signature-fixture additions

Base: `1b83e00f0e49a8703d0a6fef1291ccc538ca732e`. Protocol section references
below identify normative clauses; NCV0 IDs identify existing ledger families,
not claims of complete family coverage. Production behavior is unchanged.

| Protocol / ledger clause | Valid control | Rejection case | Boundary evidence / limitation |
| --- | --- | --- | --- |
| §3 compressed key; NCV0-022 | Original valid public-key authorization | `signature_auth_key_prefix.ncpv`, exact 33-byte prefix04 | `OwnerCompressedKeyBoundaries` checks 32/33/34-byte key parsing; complete curve-point corpus remains partial |
| §3 strict DER; NCV0-022 | Original valid signature | `signature_auth_der_tag.ncpv`, sequence tag31 | `OwnerDerScalarAndLowSBoundaries` covers public scalar/low-S boundaries; parser acceptance is not ECDSA validity |
| §8 exactly two pushes; NCV0-017/022 | Original valid authorization | `signature_auth_trailing.ncpv`, one extra byte | `SignatureAuthorizationBindsSingleFaultMutations` checks exact mutation and restored transaction |
| §8 signature push9..73; NCV0-017/022 | Original valid push71 | `signature_auth_push_below.ncpv` and `signature_auth_push_above.ncpv` | `SignatureAuthorizationRejectsAdjacentPushLengths` checks8/74; existing `CorpusPushBoundaries` covers rejecting9/73, not maximum-valid ECDSA |
| §§7–8 supported locking condition; NCV0-017 | Original P2PKH fixture | `signature_auth_unsupported_lock.ncpv`, lock51 | Existing storage-then-spend test distinguishes output admission from spend authorization; zero-valued-output retention remains separately incomplete |
| §§8–9 conservation and fee; NCV0-016 | Original input5,000,000,000/output4,900,000,000, fee100,000,000 | `signature_auth_amount_insufficient.ncpv`, input below output by1 | `signature_auth_amount_equal.ncpv` accepts equality/fee0; `SignatureAuthorizationPreimageAndReferencedAmount` checks exact golden preimage/digest and unchanged transaction/signature |

All fourteen signature records replay in `SignatureAuthorizationCorpus` through
the existing public validator and check a controlled two-coin view for mutation.
The eight additional records preserve every original corpus hash. Amount-only
records are supplied API coin contexts, not independently valid chain histories.
No input-amount field is added to sighash; no script interpreter or selector is
introduced. Full multi-input, maximum-valid signature, production-limit and
failure-model evidence remain incomplete.

Approved integer difficulty calculations still require reviewed complete
ancestry/header fixtures before full adapter replay. Scaling-failure, ancestry,
Synchronizer inheritance and atomicity contradictions remain open. No copied
arithmetic helper or unreviewed profile substitutes for that evidence. Gate 1
remains FAIL / NOT FROZEN; Gate 2 remains incomplete; MAINNET remains locked.

## TASK022 approved difficulty examples (partial Gate 2 evidence)

These assertions bind protocol §15 / C19 / NCV0-023 only for the explicitly
listed cases. The vector arithmetic does not close NCV0-024's parameter
precondition assertions or every C19 rule.

The test-only `difficulty_adjustment` corpus adds seventeen NCPV1 records replayed by
`ProtocolConformance.DifficultyVectorsReplayImmutableNetworkHistories` through
the existing TESTNET/REGTEST `NetworkChainInitializer` and
`ChainState::AcceptBlock` path. The TESTNET cases construct and validate a
complete 2014-block prefix using the immutable TESTNET parameters before
testing retarget elapsed times 302399/302400/302401, the 1200/1201-second
minimum-difficulty threshold after an accepted retarget, the upper clamp one
second below, exactly four timespans, and one second above, a powLimit cap, and
wrong-bits rejections on both upper-clamp neighbors.
Rejections compare the active chain, indexed blocks, all tracked
coinbase UTXOs and state counts before and after. REGTEST tests its actual
no-retargeting parameters and wrong-bits rejection.

`test/data/protocol/FORMAT.md` lists every record and arithmetic field. The
integer product, quotient, remainder, compact-represented target and truncation
loss are independently generated from immutable parameters and bound by the
corpus manifest; candidate acceptance is checked against the real chain-state
API, not a copied difficulty implementation. This does not prove every
intermediate through a public arithmetic API.

Coverage remains partial: seven TESTNET records exercise the upper clamp and
powLimit cap. The upper-clamp history includes one accepted minimum-difficulty
recovery segment as setup; it does not establish recovery-path triads or
distinguish all traversal cases. The powLimit-cap vector's quotient is 257 bits
and expects the specified powLimit result. Three separate unit assertions call
the existing private `ChainState::ScaleTarget` through a BUILD_TESTING-gated
friend seam: quotient values `2^256-2` and `2^256-1` are returned exactly,
while `2^256` is rejected as unrepresentable. These assertions establish the
helper's exact 256-bit representability boundary, but do not close caller-context
classification for other scaling failures. The REGTEST
inheritance vector cannot distinguish inherited bits from a constant powLimit,
because the accepted parent bits equal powLimit. No test-only difficulty
profile is used. TESTNET recovery remains `IMPLEMENTED BUT INSUFFICIENTLY
TESTED`; Gate 2 remains incomplete and Gate 1 remains **FAIL / NOT FROZEN**.
