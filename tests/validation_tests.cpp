#include <gtest/gtest.h>

#include "chain/network_chainstate.hpp"
#include "chain/validation.hpp"
#include "consensus/network_params.hpp"
#include "node/mining_helpers.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using nova::chain::BlockValidationContext;
using nova::chain::BlockValidationError;
using nova::chain::BlockValidationParams;
using nova::chain::ConnectBlock;
using nova::chain::DisconnectBlock;
using nova::chain::UTXOKey;
using nova::chain::UTXOSet;
using nova::consensus::ChainParams;
using nova::consensus::COIN;
using nova::consensus::INITIAL_SUBSIDY;
using nova::consensus::MAX_MONEY;
using nova::primitives::Block;
using nova::primitives::BlockLimits;
using nova::primitives::OutPoint;
using nova::primitives::Transaction;
using nova::primitives::TransactionLimits;
using nova::primitives::TxInput;
using nova::primitives::TxOutput;

struct Scenario final {
    BlockValidationParams parameters;
    BlockValidationContext context;
    Block block;
    UTXOSet utxos;
    std::vector<std::uint8_t> locking_script;
    UTXOKey spent_key;
};

nova::crypto::Hash256 HashWithLastByte(const std::uint8_t value)
{
    nova::crypto::Hash256::Bytes bytes{};
    bytes.back() = value;
    return nova::crypto::Hash256{bytes};
}

std::optional<nova::crypto::PrivateKey> KeyFor(const std::uint8_t value)
{
    nova::crypto::PrivateKey::Bytes bytes{};
    bytes.back() = value;
    return nova::crypto::PrivateKey::FromBytes(bytes);
}

std::vector<std::uint8_t> P2pkhScript(const nova::crypto::PublicKey& public_key)
{
    const auto key_hash = nova::crypto::Hash160Digest(public_key.SerializeCompressed());
    EXPECT_TRUE(key_hash.has_value());
    std::vector<std::uint8_t> script{0x76U, 0xA9U, 0x14U};
    if (!key_hash.has_value()) {
        return script;
    }
    script.insert(script.end(), key_hash->begin(), key_hash->end());
    script.insert(script.end(), {0x88U, 0xACU});
    return script;
}

bool SignInput(Transaction& transaction, const nova::crypto::PrivateKey& signing_key,
               const nova::crypto::PublicKey& public_key,
               const std::span<const std::uint8_t> locking_script, const TransactionLimits& limits,
               const std::size_t input_index = 0U)
{
    const auto digest =
        nova::chain::ComputeSignatureHash(transaction, input_index, locking_script, limits, 1U);
    if (!digest.has_value()) {
        return false;
    }
    const auto signature = signing_key.Sign(*digest);
    if (!signature.has_value()) {
        return false;
    }
    const auto der = signature->SerializeDer();
    if (der.size() + 1U > 73U) {
        return false;
    }
    std::vector<std::uint8_t> script;
    script.reserve(der.size() + 36U);
    script.push_back(static_cast<std::uint8_t>(der.size() + 1U));
    script.insert(script.end(), der.begin(), der.end());
    script.push_back(0x01U);
    script.push_back(0x21U);
    const auto& serialized_key = public_key.SerializeCompressed();
    script.insert(script.end(), serialized_key.begin(), serialized_key.end());
    transaction.inputs.at(input_index).script_sig = std::move(script);
    return true;
}

bool MineHeader(nova::primitives::BlockHeader& header)
{
    const auto mined = nova::consensus::MineRegtestBlock(header, 4'096U);
    if (!mined.has_value()) {
        return false;
    }
    header = mined->header;
    return true;
}

bool FinalizeBlock(Block& block, const TransactionLimits& limits)
{
    const auto root = nova::primitives::ComputeMerkleRoot(block.transactions, limits);
    if (!root.has_value()) {
        return false;
    }
    block.header.merkle_root = *root;
    return MineHeader(block.header);
}

Transaction Coinbase(const nova::primitives::Amount value)
{
    return Transaction{1,
                       std::vector<TxInput>{TxInput{
                           OutPoint{nova::crypto::Hash256{}, 0xFFFF'FFFFU}, {0x01U, 0x0AU}, 0U}},
                       std::vector<TxOutput>{TxOutput{value, {0x51U}}}, 0U};
}

std::vector<std::uint8_t> MinimalCoinbaseHeightScript(const std::uint32_t height)
{
    if (height == 0U) {
        return {0U};
    }
    std::vector<std::uint8_t> encoded;
    auto remaining = height;
    while (remaining != 0U) {
        encoded.push_back(static_cast<std::uint8_t>(remaining & 0xFFU));
        remaining >>= 8U;
    }
    if ((encoded.back() & 0x80U) != 0U) {
        encoded.push_back(0U);
    }
    encoded.insert(encoded.begin(), static_cast<std::uint8_t>(encoded.size()));
    return encoded;
}

void PopulateScenario(Scenario& scenario, const bool seed_is_coinbase = false,
                      const std::uint32_t seed_height = 0U)
{
    constexpr TransactionLimits kTransactionLimits{MAX_MONEY, 100'000U, 8U, 8U, 128U};
    constexpr BlockLimits kBlockLimits{kTransactionLimits, 100'000U, 8U, 64U};
    scenario.parameters = BlockValidationParams{kBlockLimits,
                                                nova::consensus::RegtestPowParameters(),
                                                ChainParams{COIN, MAX_MONEY, INITIAL_SUBSIDY, 10U},
                                                2U,
                                                500'000'000U,
                                                0xFFFF'FFFFU,
                                                1U,
                                                600U};
    scenario.context = BlockValidationContext{HashWithLastByte(0xA0U), 10U, 1'000U, 1'500U};

    const auto private_key = KeyFor(1U);
    ASSERT_TRUE(private_key.has_value());
    const auto public_key = private_key->DerivePublicKey();
    ASSERT_TRUE(public_key.has_value());
    scenario.locking_script = P2pkhScript(*public_key);
    scenario.spent_key = UTXOKey{HashWithLastByte(0x11U), 0U};
    ASSERT_TRUE(scenario.utxos.AddCoin(
        scenario.spent_key, nova::chain::Coin{TxOutput{50LL * COIN, scenario.locking_script},
                                              seed_height, seed_is_coinbase}));

    Transaction spend{1,
                      std::vector<TxInput>{TxInput{OutPoint{scenario.spent_key.transaction_id,
                                                            scenario.spent_key.output_index},
                                                   {},
                                                   0xFFFF'FFFFU}},
                      std::vector<TxOutput>{TxOutput{49LL * COIN, scenario.locking_script}}, 0U};
    ASSERT_TRUE(
        SignInput(spend, *private_key, *public_key, scenario.locking_script, kTransactionLimits));

    scenario.block =
        Block{{1, scenario.context.parent_block_id, nova::crypto::Hash256{}, 1'200U, 0U},
              {Coinbase(26LL * COIN), std::move(spend)}};
    ASSERT_TRUE(FinalizeBlock(scenario.block, kTransactionLimits));
}

void ResignFirstSpend(Scenario& scenario, const std::uint8_t key_marker = 1U)
{
    const auto private_key = KeyFor(key_marker);
    ASSERT_TRUE(private_key.has_value());
    const auto locking_key = KeyFor(1U);
    ASSERT_TRUE(locking_key.has_value());
    const auto public_key = locking_key->DerivePublicKey();
    ASSERT_TRUE(public_key.has_value());
    ASSERT_TRUE(SignInput(scenario.block.transactions.at(1), *private_key, *public_key,
                          scenario.locking_script,
                          scenario.parameters.block_limits.transaction_limits));
    ASSERT_TRUE(FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));
}

TEST(BlockValidation, ConnectsAndDisconnectsOneSignedBlockAtomically)
{
    Scenario scenario;
    PopulateScenario(scenario);

    const auto connected =
        ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos);
    ASSERT_EQ(connected.error, BlockValidationError::kNone);
    ASSERT_TRUE(connected.connected.has_value());
    EXPECT_FALSE(scenario.utxos.HaveCoin(scenario.spent_key));
    EXPECT_EQ(scenario.utxos.size(), 2U);
    EXPECT_EQ(DisconnectBlock(*connected.connected, scenario.utxos), BlockValidationError::kNone);
    EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
    EXPECT_EQ(scenario.utxos.size(), 1U);
}

TEST(BlockValidation, AllowsOrderedRegularDependenciesAndRejectsForwardReferences)
{
    Scenario ordered;
    PopulateScenario(ordered);
    const auto key = KeyFor(1U);
    ASSERT_TRUE(key.has_value());
    const auto public_key = key->DerivePublicKey();
    ASSERT_TRUE(public_key.has_value());
    const auto parent_id =
        ordered.block.transactions.at(1).TxId(ordered.parameters.block_limits.transaction_limits);
    ASSERT_TRUE(parent_id.has_value());
    Transaction child{1, std::vector<TxInput>{TxInput{OutPoint{*parent_id, 0U}, {}, 0xFFFF'FFFFU}},
                      std::vector<TxOutput>{TxOutput{48LL * COIN, ordered.locking_script}}, 0U};
    ASSERT_TRUE(SignInput(child, *key, *public_key, ordered.locking_script,
                          ordered.parameters.block_limits.transaction_limits));
    ordered.block.transactions.push_back(child);
    ASSERT_TRUE(FinalizeBlock(ordered.block, ordered.parameters.block_limits.transaction_limits));
    const auto connected =
        ConnectBlock(ordered.block, ordered.context, ordered.parameters, ordered.utxos);
    ASSERT_EQ(connected.error, BlockValidationError::kNone);
    ASSERT_TRUE(connected.connected.has_value());
    EXPECT_EQ(ordered.utxos.size(), 2U);
    EXPECT_EQ(DisconnectBlock(*connected.connected, ordered.utxos), BlockValidationError::kNone);
    EXPECT_TRUE(ordered.utxos.HaveCoin(ordered.spent_key));

    Scenario forward;
    PopulateScenario(forward);
    const auto forward_key = KeyFor(1U);
    ASSERT_TRUE(forward_key.has_value());
    const auto forward_public_key = forward_key->DerivePublicKey();
    ASSERT_TRUE(forward_public_key.has_value());
    const auto forward_parent_id =
        forward.block.transactions.at(1).TxId(forward.parameters.block_limits.transaction_limits);
    ASSERT_TRUE(forward_parent_id.has_value());
    Transaction forward_child{
        1, std::vector<TxInput>{TxInput{OutPoint{*forward_parent_id, 0U}, {}, 0xFFFF'FFFFU}},
        std::vector<TxOutput>{TxOutput{48LL * COIN, forward.locking_script}}, 0U};
    ASSERT_TRUE(SignInput(forward_child, *forward_key, *forward_public_key, forward.locking_script,
                          forward.parameters.block_limits.transaction_limits));
    forward.block.transactions.insert(forward.block.transactions.begin() + 1U, forward_child);
    ASSERT_TRUE(FinalizeBlock(forward.block, forward.parameters.block_limits.transaction_limits));
    const auto rejected =
        ConnectBlock(forward.block, forward.context, forward.parameters, forward.utxos);
    EXPECT_EQ(rejected.error, BlockValidationError::kMissingUtxo);
    EXPECT_TRUE(forward.utxos.HaveCoin(forward.spent_key));
    EXPECT_EQ(forward.utxos.size(), 1U);
}

TEST(BlockValidation, RejectsSameBlockCoinbaseSpendWithoutStateMutation)
{
    Scenario scenario;
    PopulateScenario(scenario);
    scenario.parameters.coinbase_maturity = 0U;
    const auto coinbase_id = scenario.block.transactions.front().TxId(
        scenario.parameters.block_limits.transaction_limits);
    ASSERT_TRUE(coinbase_id.has_value());
    scenario.block.transactions.push_back(
        Transaction{1, std::vector<TxInput>{TxInput{OutPoint{*coinbase_id, 0U}, {}, 0xFFFF'FFFFU}},
                    std::vector<TxOutput>{{25LL * COIN, scenario.locking_script}}, 0U});
    ASSERT_TRUE(FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));

    const auto result =
        ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos);
    EXPECT_EQ(result.error, BlockValidationError::kMissingUtxo);
    EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
    EXPECT_EQ(scenario.utxos.size(), 1U);
}

TEST(BlockValidation, RejectsPreviousBlockMismatchBeforeStateMutation)
{
    Scenario scenario;
    PopulateScenario(scenario);
    scenario.block.header.previous_block_id = HashWithLastByte(0xA1U);
    EXPECT_EQ(
        ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos).error,
        BlockValidationError::kPreviousBlockMismatch);
    EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
}

TEST(BlockValidation, RejectsProofOfWorkFailures)
{
    Scenario bad_pow;
    PopulateScenario(bad_pow);
    const auto target = nova::consensus::TargetFromCompact(bad_pow.block.header.bits,
                                                           bad_pow.parameters.pow_parameters);
    ASSERT_TRUE(target.target.has_value());
    bool found_invalid_nonce = false;
    for (std::uint32_t attempt = 0U; attempt < 32U; ++attempt) {
        ++bad_pow.block.header.nonce;
        const auto hash = nova::primitives::ComputeBlockHash(bad_pow.block.header);
        ASSERT_TRUE(hash.has_value());
        if (!nova::consensus::CheckProofOfWork(*hash, *target.target)) {
            found_invalid_nonce = true;
            break;
        }
    }
    ASSERT_TRUE(found_invalid_nonce);
    EXPECT_EQ(ConnectBlock(bad_pow.block, bad_pow.context, bad_pow.parameters, bad_pow.utxos).error,
              BlockValidationError::kBadProofOfWork);
}

TEST(BlockValidation, RejectsBadMerkleRootWithValidProofOfWork)
{
    Scenario scenario;
    PopulateScenario(scenario);
    scenario.block.header.merkle_root = HashWithLastByte(0x55U);
    ASSERT_TRUE(MineHeader(scenario.block.header));
    EXPECT_EQ(
        ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos).error,
        BlockValidationError::kBadMerkleRoot);
}

TEST(BlockValidation, RejectsMissingUtxoBeforeSignatureChecking)
{
    Scenario scenario;
    PopulateScenario(scenario);
    scenario.block.transactions.at(1).inputs.front().previous_output.transaction_id =
        HashWithLastByte(0x12U);
    ASSERT_TRUE(FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));
    EXPECT_EQ(
        ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos).error,
        BlockValidationError::kMissingUtxo);
}

TEST(BlockValidation, RejectsTimestampCoinbaseHeightAndNonfinalTransactions)
{
    Scenario old_time;
    PopulateScenario(old_time);
    old_time.block.header.time = old_time.context.median_time_past;
    ASSERT_TRUE(MineHeader(old_time.block.header));
    EXPECT_EQ(
        ConnectBlock(old_time.block, old_time.context, old_time.parameters, old_time.utxos).error,
        BlockValidationError::kTimeTooOld);

    Scenario wrong_coinbase_height;
    PopulateScenario(wrong_coinbase_height);
    wrong_coinbase_height.block.transactions.front().inputs.front().script_sig = {0x01U, 0x09U};
    ASSERT_TRUE(FinalizeBlock(wrong_coinbase_height.block,
                              wrong_coinbase_height.parameters.block_limits.transaction_limits));
    EXPECT_EQ(ConnectBlock(wrong_coinbase_height.block, wrong_coinbase_height.context,
                           wrong_coinbase_height.parameters, wrong_coinbase_height.utxos)
                  .error,
              BlockValidationError::kInvalidCoinbaseHeight);

    Scenario nonfinal;
    PopulateScenario(nonfinal);
    nonfinal.block.transactions.at(1).inputs.front().sequence = 0U;
    nonfinal.block.transactions.at(1).lock_time = nonfinal.context.height;
    ResignFirstSpend(nonfinal);
    EXPECT_EQ(
        ConnectBlock(nonfinal.block, nonfinal.context, nonfinal.parameters, nonfinal.utxos).error,
        BlockValidationError::kNonFinalTransaction);
}

TEST(BlockValidation, RejectsInvalidSignatureWithNoStateMutation)
{
    Scenario scenario;
    PopulateScenario(scenario);
    ResignFirstSpend(scenario, 2U);
    EXPECT_EQ(
        ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos).error,
        BlockValidationError::kInvalidSignature);
    EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
}

TEST(BlockValidation, RejectsUnsupportedReferencedLockingScriptWithoutMutation)
{
    Scenario scenario;
    PopulateScenario(scenario);
    const UTXOKey unsupported{HashWithLastByte(0x42U), 0U};
    ASSERT_TRUE(scenario.utxos.AddCoin(unsupported, {{50LL * COIN, {0x51U}}, 0U, false}));
    auto& spend = scenario.block.transactions.at(1);
    spend.inputs.front().previous_output =
        OutPoint{unsupported.transaction_id, unsupported.output_index};
    spend.inputs.front().script_sig.clear();
    ASSERT_TRUE(FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));
    const auto result =
        ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos);
    EXPECT_EQ(result.error, BlockValidationError::kUnsupportedLockingScript);
    EXPECT_TRUE(scenario.utxos.HaveCoin(unsupported));
    EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
    EXPECT_EQ(scenario.utxos.size(), 2U);
}

TEST(BlockValidation, StoresUnsupportedOutputsButRejectsTheirSpendWithoutMutation)
{
    Scenario scenario;
    PopulateScenario(scenario);
    scenario.block.transactions.at(1).outputs.front().script_pubkey = {0x51U};
    ResignFirstSpend(scenario);
    const auto transaction_id =
        scenario.block.transactions.at(1).TxId(scenario.parameters.block_limits.transaction_limits);
    ASSERT_TRUE(transaction_id.has_value());

    const auto connected =
        ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos);
    ASSERT_EQ(connected.error, BlockValidationError::kNone);
    const UTXOKey unsupported{*transaction_id, 0U};
    const auto stored = scenario.utxos.GetCoin(unsupported);
    ASSERT_TRUE(stored.has_value());
    EXPECT_EQ(stored->output.script_pubkey, std::vector<std::uint8_t>({0x51U}));

    const Transaction attempted_spend{
        1, std::vector<TxInput>{TxInput{OutPoint{*transaction_id, 0U}, {}, 0xFFFF'FFFFU}},
        std::vector<TxOutput>{{48LL * COIN, scenario.locking_script}}, 0U};
    const auto result = nova::chain::ValidateTransactionAgainstUTXOSet(
        attempted_spend, {scenario.context.height + 1U, scenario.context.median_time_past},
        scenario.parameters, scenario.utxos);
    EXPECT_EQ(result.error, BlockValidationError::kUnsupportedLockingScript);
    EXPECT_TRUE(scenario.utxos.HaveCoin(unsupported));
    EXPECT_EQ(scenario.utxos.size(), 2U);
}

TEST(SignatureHash, CommitsToTransactionFieldsAndRejectsInvalidSelectorOrInput)
{
    Scenario scenario;
    PopulateScenario(scenario);
    const auto& transaction = scenario.block.transactions.at(1);
    const auto original =
        nova::chain::ComputeSignatureHash(transaction, 0U, scenario.locking_script,
                                          scenario.parameters.block_limits.transaction_limits, 1U);
    ASSERT_TRUE(original.has_value());

    auto changed_output = transaction;
    --changed_output.outputs.front().value;
    const auto output_digest =
        nova::chain::ComputeSignatureHash(changed_output, 0U, scenario.locking_script,
                                          scenario.parameters.block_limits.transaction_limits, 1U);
    ASSERT_TRUE(output_digest.has_value());
    EXPECT_NE(*original, *output_digest);

    auto changed_sequence = transaction;
    --changed_sequence.inputs.front().sequence;
    const auto sequence_digest =
        nova::chain::ComputeSignatureHash(changed_sequence, 0U, scenario.locking_script,
                                          scenario.parameters.block_limits.transaction_limits, 1U);
    ASSERT_TRUE(sequence_digest.has_value());
    EXPECT_NE(*original, *sequence_digest);

    EXPECT_FALSE(
        nova::chain::ComputeSignatureHash(transaction, 0U, scenario.locking_script,
                                          scenario.parameters.block_limits.transaction_limits, 2U)
            .has_value());
    EXPECT_FALSE(
        nova::chain::ComputeSignatureHash(transaction, 1U, scenario.locking_script,
                                          scenario.parameters.block_limits.transaction_limits, 1U)
            .has_value());
}

TEST(SignatureHash, HasFixedPreimageAndDigestVector)
{
    const Transaction transaction{
        2,
        std::vector<TxInput>{
            TxInput{OutPoint{HashWithLastByte(0x11U), 3U}, {0xAAU}, 0x0102'0304U},
            TxInput{OutPoint{HashWithLastByte(0x22U), 4U}, {0xBBU, 0xCCU}, 0x0506'0708U}},
        std::vector<TxOutput>{{9, {0x51U}}, {10, {0x52U, 0x53U}}}, 0x0A0B'0C0DU};
    constexpr TransactionLimits kLimits{MAX_MONEY, 100'000U, 8U, 8U, 128U};
    const std::array<std::uint8_t, 120U> expected_preimage{
        0x02U, 0x00U, 0x00U, 0x00U, 0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
        0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
        0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
        0x11U, 0x03U, 0x00U, 0x00U, 0x00U, 0x00U, 0x04U, 0x03U, 0x02U, 0x01U, 0x00U, 0x00U,
        0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
        0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
        0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x22U, 0x04U, 0x00U, 0x00U, 0x00U, 0x03U, 0x76U,
        0xA9U, 0x14U, 0x08U, 0x07U, 0x06U, 0x05U, 0x02U, 0x09U, 0x00U, 0x00U, 0x00U, 0x00U,
        0x00U, 0x00U, 0x00U, 0x01U, 0x51U, 0x0AU, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
        0x00U, 0x02U, 0x52U, 0x53U, 0x0DU, 0x0CU, 0x0BU, 0x0AU, 0x01U, 0x00U, 0x00U, 0x00U};
    const auto expected_digest = nova::crypto::Hash256::FromHex(
        "f3f9095b2132b2739f3dc452d27162b07d7d2072b1ea8d2ff81447572a260b7f");
    ASSERT_TRUE(expected_digest.has_value());
    const auto independent_digest = nova::crypto::Hash256::DoubleSha256(expected_preimage);
    ASSERT_TRUE(independent_digest.has_value());
    EXPECT_EQ(*independent_digest, *expected_digest);

    const auto computed = nova::chain::ComputeSignatureHash(
        transaction, 1U, std::array<std::uint8_t, 3U>{0x76U, 0xA9U, 0x14U}, kLimits, 1U);
    ASSERT_TRUE(computed.has_value());
    EXPECT_EQ(*computed, *expected_digest);
}

TEST(BlockValidation, RejectsImmatureCoinbaseAndInsufficientInputs)
{
    Scenario immature;
    PopulateScenario(immature, true, 9U);
    EXPECT_EQ(
        ConnectBlock(immature.block, immature.context, immature.parameters, immature.utxos).error,
        BlockValidationError::kImmatureCoinbase);

    Scenario insufficient;
    PopulateScenario(insufficient);
    insufficient.block.transactions.at(1).outputs.front().value = 51LL * COIN;
    ResignFirstSpend(insufficient);
    EXPECT_EQ(ConnectBlock(insufficient.block, insufficient.context, insufficient.parameters,
                           insufficient.utxos)
                  .error,
              BlockValidationError::kInputValueTooLow);
}

TEST(BlockValidation, RejectsInflationAndCrossTransactionDoubleSpends)
{
    Scenario inflation;
    PopulateScenario(inflation);
    inflation.block.transactions.front().outputs.front().value = 26LL * COIN + 1LL;
    ASSERT_TRUE(
        FinalizeBlock(inflation.block, inflation.parameters.block_limits.transaction_limits));
    EXPECT_EQ(
        ConnectBlock(inflation.block, inflation.context, inflation.parameters, inflation.utxos)
            .error,
        BlockValidationError::kInvalidCoinbaseReward);

    Scenario double_spend;
    PopulateScenario(double_spend);
    auto second_spend = double_spend.block.transactions.at(1);
    second_spend.lock_time = 1U;
    const auto private_key = KeyFor(1U);
    ASSERT_TRUE(private_key.has_value());
    const auto public_key = private_key->DerivePublicKey();
    ASSERT_TRUE(public_key.has_value());
    ASSERT_TRUE(SignInput(second_spend, *private_key, *public_key, double_spend.locking_script,
                          double_spend.parameters.block_limits.transaction_limits));
    double_spend.block.transactions.push_back(std::move(second_spend));
    double_spend.block.transactions.front().outputs.front().value = 27LL * COIN;
    ASSERT_TRUE(
        FinalizeBlock(double_spend.block, double_spend.parameters.block_limits.transaction_limits));
    EXPECT_EQ(ConnectBlock(double_spend.block, double_spend.context, double_spend.parameters,
                           double_spend.utxos)
                  .error,
              BlockValidationError::kDoubleSpend);
}

TEST(MainnetMoneyConservation, SignedTransactionsCannotCreateOneAtomicUnit)
{
    for (const auto difference : {-1LL, 0LL, 1LL}) {
        Scenario scenario;
        PopulateScenario(scenario);
        scenario.block.transactions.at(1).outputs.front().value = 50LL * COIN + difference;
        ResignFirstSpend(scenario);
        const auto before = scenario.utxos.GetCoin(scenario.spent_key);
        ASSERT_TRUE(before.has_value());
        const auto result = nova::chain::ValidateTransactionAgainstUTXOSet(
            scenario.block.transactions.at(1),
            {scenario.context.height, scenario.context.median_time_past}, scenario.parameters,
            scenario.utxos);
        if (difference > 0) {
            EXPECT_EQ(result.error, BlockValidationError::kInputValueTooLow);
        } else {
            EXPECT_EQ(result.error, BlockValidationError::kNone);
            EXPECT_EQ(result.fee, -difference);
        }
        const auto after = scenario.utxos.GetCoin(scenario.spent_key);
        ASSERT_TRUE(after.has_value());
        EXPECT_EQ(after->output.value, before->output.value);
        EXPECT_EQ(scenario.utxos.size(), 1U);
    }
}

TEST(MainnetMoneyConservation, CheckedInputSumRejectsOverflowBeforeSecondAuthorization)
{
    Scenario scenario;
    PopulateScenario(scenario);
    const UTXOKey second{HashWithLastByte(0x22U), 0U};
    ASSERT_TRUE(scenario.utxos.AddCoin(second, {{MAX_MONEY, scenario.locking_script}, 0U, false}));
    scenario.block.transactions.at(1).inputs.push_back(
        {{second.transaction_id, second.output_index}, {}, 0xFFFF'FFFFU});
    ResignFirstSpend(scenario);
    const auto result = nova::chain::ValidateTransactionAgainstUTXOSet(
        scenario.block.transactions.at(1),
        {scenario.context.height, scenario.context.median_time_past}, scenario.parameters,
        scenario.utxos);
    EXPECT_EQ(result.error, BlockValidationError::kInputAmountOverflow);
    EXPECT_EQ(scenario.utxos.size(), 2U);
}

TEST(MainnetConsensusBoundary, CoinbaseMaturityAtThresholdAndAdjacentHeights)
{
    for (const auto seed_height : {7U, 8U, 9U}) {
        Scenario scenario;
        PopulateScenario(scenario, true, seed_height);
        const auto result = nova::chain::ValidateTransactionAgainstUTXOSet(
            scenario.block.transactions.at(1), {10U, 1'000U}, scenario.parameters, scenario.utxos);
        EXPECT_EQ(result.error, seed_height > 8U ? BlockValidationError::kImmatureCoinbase
                                                 : BlockValidationError::kNone);
        EXPECT_EQ(scenario.utxos.size(), 1U);
    }
}

TEST(MainnetConsensusBoundary, LocktimeHeightAndTimeEqualityAndSequenceOverride)
{
    for (const auto comparison : {10U, 500'000'010U}) {
        for (const auto locktime : {comparison - 1U, comparison, comparison + 1U}) {
            for (const auto sequence : {0U, 0xFFFF'FFFFU}) {
                Scenario scenario;
                PopulateScenario(scenario);
                auto& spend = scenario.block.transactions.at(1);
                spend.lock_time = locktime;
                spend.inputs.front().sequence = sequence;
                if (comparison >= 500'000'000U) {
                    scenario.context.median_time_past = comparison;
                    scenario.context.validation_time = comparison + 100U;
                    scenario.block.header.time = comparison + 1U;
                }
                ResignFirstSpend(scenario);
                const auto result = nova::chain::ConnectBlock(scenario.block, scenario.context,
                                                              scenario.parameters, scenario.utxos);
                const bool final = sequence == 0xFFFF'FFFFU || locktime < comparison;
                EXPECT_EQ(result.error, final ? BlockValidationError::kNone
                                              : BlockValidationError::kNonFinalTransaction);
            }
        }
    }
}

TEST(MainnetConsensusBoundary, TimestampMedianAndFutureLimitEquality)
{
    for (const auto timestamp : {1'000U, 1'001U, 2'100U, 2'101U}) {
        Scenario scenario;
        PopulateScenario(scenario);
        scenario.block.header.time = timestamp;
        ASSERT_TRUE(MineHeader(scenario.block.header));
        const auto result = nova::chain::CheckBlockHeader(scenario.block.header, scenario.context,
                                                          scenario.parameters);
        const auto expected = timestamp <= 1'000U  ? BlockValidationError::kTimeTooOld
                              : timestamp > 2'100U ? BlockValidationError::kTimeTooNew
                                                   : BlockValidationError::kNone;
        EXPECT_EQ(result, expected);
    }
}

TEST(MainnetConsensusBoundary, CoversLowerEvenMedianAndFutureBoundaries)
{
    for (const auto timestamp : {4U, 5U, 604U, 605U}) {
        Scenario scenario;
        PopulateScenario(scenario);
        scenario.context.median_time_past = 4U;
        scenario.context.validation_time = 4U;
        scenario.block.header.time = timestamp;
        ASSERT_TRUE(MineHeader(scenario.block.header));
        const auto result = nova::chain::CheckBlockHeader(scenario.block.header, scenario.context,
                                                          scenario.parameters);
        const auto expected = timestamp <= 4U    ? BlockValidationError::kTimeTooOld
                              : timestamp > 604U ? BlockValidationError::kTimeTooNew
                                                 : BlockValidationError::kNone;
        EXPECT_EQ(result, expected);
    }
}

TEST(MainnetConsensusBoundary, RejectsNonMinimalCoinbaseHeightAndFutureTimeOverflow)
{
    Scenario nonminimal;
    PopulateScenario(nonminimal);
    nonminimal.block.transactions.front().inputs.front().script_sig = {0x02U, 0x0AU, 0x00U};
    ASSERT_TRUE(
        FinalizeBlock(nonminimal.block, nonminimal.parameters.block_limits.transaction_limits));
    EXPECT_EQ(
        ConnectBlock(nonminimal.block, nonminimal.context, nonminimal.parameters, nonminimal.utxos)
            .error,
        BlockValidationError::kInvalidCoinbaseHeight);
    EXPECT_TRUE(nonminimal.utxos.HaveCoin(nonminimal.spent_key));

    Scenario overflow;
    PopulateScenario(overflow);
    overflow.context.validation_time = std::numeric_limits<std::uint32_t>::max();
    EXPECT_EQ(
        nova::chain::CheckBlockHeader(overflow.block.header, overflow.context, overflow.parameters),
        BlockValidationError::kInvalidContext);
    EXPECT_TRUE(overflow.utxos.HaveCoin(overflow.spent_key));
}

TEST(MainnetConsensusBoundary, AcceptsMinimalOrdinaryCoinbaseHeightEncodings)
{
    for (const auto height : {1U, 127U, 128U, 255U, 256U}) {
        Scenario scenario;
        PopulateScenario(scenario);
        scenario.context.height = height;
        const auto subsidy =
            nova::consensus::GetBlockSubsidy(height, scenario.parameters.chain_parameters);
        ASSERT_TRUE(subsidy.has_value());
        scenario.block.transactions.front().outputs.front().value = *subsidy + COIN;
        scenario.block.transactions.front().inputs.front().script_sig =
            MinimalCoinbaseHeightScript(height);
        ASSERT_TRUE(
            FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));
        const auto connected =
            ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos);
        ASSERT_EQ(connected.error, BlockValidationError::kNone);
        ASSERT_TRUE(connected.connected.has_value());
        EXPECT_EQ(DisconnectBlock(*connected.connected, scenario.utxos),
                  BlockValidationError::kNone);
        EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
    }

    Scenario nonminimal;
    PopulateScenario(nonminimal);
    nonminimal.context.height = 128U;
    nonminimal.block.transactions.front().inputs.front().script_sig = {0x03U, 0x80U, 0x00U, 0x00U};
    ASSERT_TRUE(
        FinalizeBlock(nonminimal.block, nonminimal.parameters.block_limits.transaction_limits));
    EXPECT_EQ(
        ConnectBlock(nonminimal.block, nonminimal.context, nonminimal.parameters, nonminimal.utxos)
            .error,
        BlockValidationError::kInvalidCoinbaseHeight);
    EXPECT_TRUE(nonminimal.utxos.HaveCoin(nonminimal.spent_key));
}

TEST(MainnetConsensusBoundary, RejectsAlternatePushesSelectorsAndTrailingScriptBytes)
{
    for (const auto mutation : {0U, 1U, 2U, 3U}) {
        Scenario scenario;
        PopulateScenario(scenario);
        auto& script = scenario.block.transactions.at(1).inputs.front().script_sig;
        if (mutation == 0U) {
            script.at(script.front()) = 2U;
        } else if (mutation == 1U) {
            script.front() = 0x4CU;
        } else if (mutation == 2U) {
            script.at(static_cast<std::size_t>(script.front()) + 1U) = 0x4CU;
        } else {
            script.push_back(0U);
        }
        const auto result = nova::chain::ValidateTransactionAgainstUTXOSet(
            scenario.block.transactions.at(1), {10U, 1'000U}, scenario.parameters, scenario.utxos);
        EXPECT_EQ(result.error, BlockValidationError::kMalformedUnlockingScript);
        EXPECT_EQ(scenario.utxos.size(), 1U);
    }
}

TEST(MainnetConsensusBoundary, OwnerFinalityZeroAndThresholdSwitch)
{
    for (const auto locktime : {0U, 499999999U, 500000000U, 500000001U}) {
        Scenario scenario;
        PopulateScenario(scenario);
        auto& spend = scenario.block.transactions.at(1);
        spend.lock_time = locktime;
        spend.inputs.front().sequence = 0U;
        ResignFirstSpend(scenario);
        // Distinct height/time values discriminate the threshold's branch;
        // zero context makes the zero-locktime bypass observable as well.
        const auto context =
            locktime == 0U ? nova::chain::TransactionValidationContext{0U, 0U}
                           : nova::chain::TransactionValidationContext{500000001U, 500000000U};
        const auto result = nova::chain::ValidateTransactionAgainstUTXOSet(
            spend, context, scenario.parameters, scenario.utxos);
        EXPECT_EQ(result.error, locktime < 500000000U ? BlockValidationError::kNone
                                                      : BlockValidationError::kNonFinalTransaction);
        EXPECT_EQ(scenario.utxos.size(), 1U);
        EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
    }
}

TEST(MainnetConsensusBoundary, OwnerCoinbaseHeightSuffixAndSizeBounds)
{
    for (const auto size : {1U, 2U, 100U, 101U}) {
        Scenario scenario;
        PopulateScenario(scenario);
        auto& script = scenario.block.transactions.front().inputs.front().script_sig;
        script.resize(size, 0x42U);
        ASSERT_TRUE(
            FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));
        // Use the immutable network's 100-byte coinbase limit, not the older 64-byte fixture limit.
        scenario.parameters.block_limits.max_coinbase_script_size =
            nova::consensus::RegtestNetworkParams().block_limits.max_coinbase_script_size;
        EXPECT_EQ(nova::chain::CheckBlock(scenario.block, scenario.context, scenario.parameters),
                  size == 1U || size == 101U ? BlockValidationError::kInvalidCoinbaseScriptSize
                                             : BlockValidationError::kNone);
        EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
    }
    for (const auto height : {0U, std::numeric_limits<std::uint32_t>::max()}) {
        Scenario scenario;
        PopulateScenario(scenario);
        scenario.context.height = height;
        const auto subsidy =
            nova::consensus::GetBlockSubsidy(height, scenario.parameters.chain_parameters);
        ASSERT_TRUE(subsidy.has_value());
        scenario.block.transactions.front().outputs.front().value = *subsidy + COIN;
        auto& script = scenario.block.transactions.front().inputs.front().script_sig;
        script = MinimalCoinbaseHeightScript(height);
        script.push_back(0x42U);
        ASSERT_TRUE(
            FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));
        const auto connected =
            ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos);
        ASSERT_EQ(connected.error, BlockValidationError::kNone);
        ASSERT_TRUE(connected.connected.has_value());
        ASSERT_EQ(DisconnectBlock(*connected.connected, scenario.utxos),
                  BlockValidationError::kNone);
        script.front() ^= 1U;
        ASSERT_TRUE(
            FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));
        EXPECT_EQ(
            ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos)
                .error,
            BlockValidationError::kInvalidCoinbaseHeight);
        EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
    }
}

TEST(BlockValidation, LocalMiningCoinbaseHeightEncodingMatchesValidatorBoundaries)
{
    struct Case {
        std::uint32_t height;
        std::vector<std::uint8_t> bytes;
    };
    const std::vector<Case> cases{
        {127U, {1U, 0x7FU}},
        {128U, {2U, 0x80U, 0U}},
        {32767U, {2U, 0xFFU, 0x7FU}},
        {32768U, {3U, 0U, 0x80U, 0U}},
        {65535U, {3U, 0xFFU, 0xFFU, 0U}},
        {65536U, {3U, 0U, 0U, 1U}},
        {std::numeric_limits<std::uint32_t>::max(), {5U, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0U}}};
    EXPECT_EQ(nova::node::CoinbaseHeightScript(0U), std::vector<std::uint8_t>{0U});
    for (const auto& item : cases) {
        Scenario scenario;
        PopulateScenario(scenario);
        scenario.context.height = item.height;
        const auto subsidy =
            nova::consensus::GetBlockSubsidy(item.height, scenario.parameters.chain_parameters);
        ASSERT_TRUE(subsidy.has_value());
        scenario.block.transactions.front().outputs.front().value = *subsidy + COIN;
        auto& script = scenario.block.transactions.front().inputs.front().script_sig;
        script = nova::node::CoinbaseHeightScript(item.height);
        EXPECT_EQ(script, item.bytes);
        ASSERT_TRUE(
            FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));
        const auto accepted =
            ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos);
        ASSERT_EQ(accepted.error, BlockValidationError::kNone);
        ASSERT_TRUE(accepted.connected.has_value());
        ASSERT_EQ(DisconnectBlock(*accepted.connected, scenario.utxos),
                  BlockValidationError::kNone);
        script.front() ^= 1U;
        ASSERT_TRUE(
            FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));
        EXPECT_EQ(
            ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos)
                .error,
            BlockValidationError::kInvalidCoinbaseHeight);
        EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
    }
}

TEST(MainnetConsensusBoundary, OwnerFutureClockExactOverflowThreshold)
{
    Scenario scenario;
    PopulateScenario(scenario);
    const auto ceiling = std::numeric_limits<std::uint32_t>::max();
    const auto limit = scenario.parameters.max_future_block_time_seconds;
    scenario.context.validation_time = ceiling - limit;
    scenario.block.header.time = ceiling;
    ASSERT_TRUE(MineHeader(scenario.block.header));
    EXPECT_EQ(
        nova::chain::CheckBlockHeader(scenario.block.header, scenario.context, scenario.parameters),
        BlockValidationError::kNone);
    ++scenario.context.validation_time;
    const auto saved_time = scenario.context.validation_time;
    EXPECT_EQ(
        nova::chain::CheckBlockHeader(scenario.block.header, scenario.context, scenario.parameters),
        BlockValidationError::kInvalidContext);
    EXPECT_EQ(scenario.context.validation_time, saved_time);
    EXPECT_TRUE(scenario.utxos.HaveCoin(scenario.spent_key));
}

using KnownCoins = std::vector<std::pair<UTXOKey, nova::chain::Coin>>;

void ExpectCompleteKnownState(const UTXOSet& state, const KnownCoins& expected)
{
    ASSERT_EQ(state.size(), expected.size());
    for (const auto& [key, coin] : expected) {
        const auto actual = state.GetCoin(key);
        ASSERT_TRUE(actual.has_value());
        EXPECT_EQ(actual->output.value, coin.output.value);
        EXPECT_EQ(actual->output.script_pubkey, coin.output.script_pubkey);
        EXPECT_EQ(actual->height, coin.height);
        EXPECT_EQ(actual->is_coinbase, coin.is_coinbase);
    }
}

TEST(MonetaryStateSafety, InvalidAmountsNeverMutateTheCompleteControlledView)
{
    for (const auto amount : {nova::primitives::Amount{-1}, MAX_MONEY + 1,
                              std::numeric_limits<nova::primitives::Amount>::min(),
                              std::numeric_limits<nova::primitives::Amount>::max()}) {
        Scenario scenario;
        PopulateScenario(scenario);
        const auto before = scenario.utxos.GetCoin(scenario.spent_key);
        ASSERT_TRUE(before.has_value());
        scenario.block.transactions.at(1).outputs.front().value = amount;
        const auto output_result = nova::chain::ValidateTransactionAgainstUTXOSet(
            scenario.block.transactions.at(1), {10U, 1'000U}, scenario.parameters, scenario.utxos);
        EXPECT_EQ(output_result.error, BlockValidationError::kInvalidTransactionStructure);
        ExpectCompleteKnownState(scenario.utxos, {{scenario.spent_key, *before}});
        scenario.block.transactions.at(1).outputs.front().value = 49LL * COIN;
        ASSERT_TRUE(scenario.utxos.SpendCoin(scenario.spent_key).has_value());
        auto hostile_coin = *before;
        hostile_coin.output.value = amount;
        ASSERT_TRUE(scenario.utxos.AddCoin(scenario.spent_key, hostile_coin));
        const auto input_result = nova::chain::ValidateTransactionAgainstUTXOSet(
            scenario.block.transactions.at(1), {10U, 1'000U}, scenario.parameters, scenario.utxos);
        EXPECT_EQ(input_result.error, BlockValidationError::kInvalidInputAmount);
        ExpectCompleteKnownState(scenario.utxos, {{scenario.spent_key, hostile_coin}});
    }
}

TEST(MonetaryStateSafety, InputSumAtCapAndOneOverIsCheckedWithCompleteStateEquality)
{
    for (const auto delta : {-1LL, 0LL, 1LL}) {
        Scenario scenario;
        PopulateScenario(scenario);
        const UTXOKey second{HashWithLastByte(0x22U), 0U};
        const nova::chain::Coin second_coin{
            {MAX_MONEY - 50LL * COIN + delta, scenario.locking_script}, 0U, false};
        ASSERT_TRUE(scenario.utxos.AddCoin(second, second_coin));
        const auto first = scenario.utxos.GetCoin(scenario.spent_key);
        ASSERT_TRUE(first.has_value());
        auto& transaction = scenario.block.transactions.at(1);
        transaction.inputs.push_back(
            {{second.transaction_id, second.output_index}, {}, 0xFFFF'FFFFU});
        const auto key = KeyFor(1U);
        ASSERT_TRUE(key.has_value());
        const auto public_key = key->DerivePublicKey();
        ASSERT_TRUE(public_key.has_value());
        for (std::size_t index = 0U; index < 2U; ++index)
            ASSERT_TRUE(SignInput(transaction, *key, *public_key, scenario.locking_script,
                                  scenario.parameters.block_limits.transaction_limits, index));
        const auto result = nova::chain::ValidateTransactionAgainstUTXOSet(
            transaction, {10U, 1'000U}, scenario.parameters, scenario.utxos);
        EXPECT_EQ(result.error, delta > 0 ? BlockValidationError::kInputAmountOverflow
                                          : BlockValidationError::kNone);
        if (delta <= 0)
            EXPECT_EQ(result.fee, MAX_MONEY + delta - 49LL * COIN);
        ExpectCompleteKnownState(scenario.utxos,
                                 {{scenario.spent_key, *first}, {second, second_coin}});
    }
}

TEST(MonetaryStateSafety, ExcessBlockFeesAndRewardDiscardEveryStagedOutput)
{
    for (const bool excessive_fee : {false, true}) {
        Scenario scenario;
        PopulateScenario(scenario);
        const UTXOKey second{HashWithLastByte(0x22U), 0U};
        const nova::chain::Coin second_coin{{MAX_MONEY, scenario.locking_script}, 0U, false};
        ASSERT_TRUE(scenario.utxos.AddCoin(second, second_coin));
        const auto first = scenario.utxos.GetCoin(scenario.spent_key);
        ASSERT_TRUE(first.has_value());
        auto spend = scenario.block.transactions.at(1);
        spend.inputs.front().previous_output = {second.transaction_id, second.output_index};
        spend.outputs.front().value = excessive_fee ? 0 : MAX_MONEY;
        const auto key = KeyFor(1U);
        ASSERT_TRUE(key.has_value());
        const auto public_key = key->DerivePublicKey();
        ASSERT_TRUE(public_key.has_value());
        ASSERT_TRUE(SignInput(spend, *key, *public_key, scenario.locking_script,
                              scenario.parameters.block_limits.transaction_limits));
        scenario.block.transactions.push_back(std::move(spend));
        ASSERT_TRUE(
            FinalizeBlock(scenario.block, scenario.parameters.block_limits.transaction_limits));
        const auto result =
            ConnectBlock(scenario.block, scenario.context, scenario.parameters, scenario.utxos);
        if (excessive_fee) {
            EXPECT_EQ(result.error, BlockValidationError::kFeeOverflow);
            EXPECT_FALSE(result.connected.has_value());
        } else {
            ASSERT_EQ(result.error, BlockValidationError::kNone);
            ASSERT_TRUE(result.connected.has_value());
            EXPECT_EQ(result.connected->total_fees, COIN);
            EXPECT_EQ(DisconnectBlock(*result.connected, scenario.utxos),
                      BlockValidationError::kNone);
        }
        ExpectCompleteKnownState(scenario.utxos,
                                 {{scenario.spent_key, *first}, {second, second_coin}});
    }
    Scenario reward;
    PopulateScenario(reward);
    const auto before = reward.utxos.GetCoin(reward.spent_key);
    ASSERT_TRUE(before.has_value());
    ++reward.block.transactions.front().outputs.front().value;
    ASSERT_TRUE(FinalizeBlock(reward.block, reward.parameters.block_limits.transaction_limits));
    const auto rejected =
        ConnectBlock(reward.block, reward.context, reward.parameters, reward.utxos);
    EXPECT_EQ(rejected.error, BlockValidationError::kInvalidCoinbaseReward);
    EXPECT_FALSE(rejected.connected.has_value());
    ExpectCompleteKnownState(reward.utxos, {{reward.spent_key, *before}});
}

TEST(MonetaryStateSafety, ActualZeroMaturityBindingAndFixtureThresholdHaveNoMutation)
{
    for (const auto* network :
         {&nova::consensus::RegtestNetworkParams(), &nova::consensus::TestnetNetworkParams()}) {
        Scenario scenario;
        PopulateScenario(scenario, true, 10U);
        const auto parameters = nova::chain::NetworkValidationParams(*network);
        ASSERT_EQ(parameters.coinbase_maturity, 0U);
        const auto coin = scenario.utxos.GetCoin(scenario.spent_key);
        ASSERT_TRUE(coin.has_value());
        for (const auto height : {9U, 10U, 11U}) {
            const auto result = nova::chain::ValidateTransactionAgainstUTXOSet(
                scenario.block.transactions.at(1), {height, 1'000U}, parameters, scenario.utxos);
            EXPECT_EQ(result.error, height < 10U ? BlockValidationError::kImmatureCoinbase
                                                 : BlockValidationError::kNone);
            ExpectCompleteKnownState(scenario.utxos, {{scenario.spent_key, *coin}});
        }
    }
    for (const auto height : {7U, 8U, 9U}) {
        Scenario fixture;
        PopulateScenario(fixture, true, height);
        const auto coin = fixture.utxos.GetCoin(fixture.spent_key);
        ASSERT_TRUE(coin.has_value());
        const auto result = nova::chain::ValidateTransactionAgainstUTXOSet(
            fixture.block.transactions.at(1), {10U, 1'000U}, fixture.parameters, fixture.utxos);
        EXPECT_EQ(result.error, height > 8U ? BlockValidationError::kImmatureCoinbase
                                            : BlockValidationError::kNone);
        ExpectCompleteKnownState(fixture.utxos, {{fixture.spent_key, *coin}});
    }
}

} // namespace
