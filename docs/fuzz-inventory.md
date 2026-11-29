# External parser fuzz coverage and missing targets

Gate 8 needs a current parser-to-target inventory plus ACTUAL run records. Target
existence/build success is not runtime/executions/crash/coverage evidence. Record
commit/patch, dependency/tool hashes, seed, corpus, size/RSS/time limits, run count,
exit code, crashes/sanitizer findings and measured coverage when available.

| Controlled input | Existing fuzz target | Remaining qualification |
| --- | --- | --- |
| Primitive scalars/CompactSize/lengths | fuzz_deserializer | Count/size/trailing and canonicality assertions, bounded corpus |
| Transaction bytes | fuzz_transaction_deserializer | Structural plus context-validity not implied by parsing |
| Block/header bytes | fuzz_block_deserializer; fuzz_network_message | State-invariance/ordinary validation fixtures remain necessary |
| Version/headers/inventory/addr/network lengths | fuzz_network_message | Enumerate every command/parser branch and hostile counts |
| DER/signature/public-key input | fuzz_script_signature | Cryptographic correctness and script authorization require independent vectors |
| Compact target | fuzz_compact_target | Signed/overflow/nonminimal/PoW-limit boundaries |
| Address/explorer request input | fuzz_address_parser | Does not automatically cover JSON-RPC or full HTTP grammar |
| Peer discovery | fuzz_peer_discovery | Queue/backoff/capacity state controls |
| Synchronization/admitted headers | fuzz_sync_admission | Transactional saturation/reconciliation |
| Body request retry state | fuzz_body_request_recovery | Budget/expiry/allocation failure controls |
| Bootstrap file reader | fuzz_bootstrap_reader | Byte cap not a time bound for arbitrary blocking streams |
| Offline journal/identity/replay | fuzz_offline_inspection | Canonical/corruption/report/resource/state immutability |
| Faucet outbound RPC HTTP/JSON-RPC response | fuzz_faucet_rpc_response | Status, Content-Length-only framing (Transfer-Encoding, folded headers and malformed field names rejected), exact txid result grammar and whole-response bound; no socket transport |
| Remaining RPC JSON/HTTP, encrypted wallet file, supporting-service HTTP/config parsers | NO COMPLETE TARGET MAPPING | Existing unit tests are not fuzz coverage. The faucet-client response parser is separately mapped; other RPC paths, wallet imports and service parsers still need bounded targets before Gate 8 PASS. |

Use bounded smoke runs with fixed seed and input/RSS limits to validate targets;
real coverage-based campaigns require independently reviewed duration/corpora and
finding triage. Never claim coverage percentage from libFuzzer feature counts.
`cov` is instrumented edge coverage in that build, not percentage of consensus.
No fuzz process may start a public service, inspect live chains or use real keys.

Instrumentation: with `NOVA_BUILD_FUZZERS=ON`, `nova_project_options` supplies
`-fsanitize=fuzzer-no-link,address,undefined` to project targets that use
`nova_apply_project_options`; each harness links the libFuzzer runtime. Verify
the exact compile command for every parser before attributing coverage. External
crypto/system libraries are not rebuilt or instrumented by this option. The
reported `cov`/`ft` counts are not percentages or proof of complete semantic
coverage; qualify instrumentation and corpus reachability before accepting a
coverage-guided security campaign.
