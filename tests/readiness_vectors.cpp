#include "readiness_fixture.hpp"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include <cstdio>
#include <iostream>

int main()
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) {
        std::cerr << "failed to set deterministic readiness stdout mode\n";
        return 1;
    }
#endif

    // depth|height|coins|block-hash digest|txid digest|non-genesis Merkle-root digest|
    // UTXO digest|active tip|chainwork
    for (const auto depth : {1U, 10U, 100U}) {
        const auto result = nova::readiness::Reorganize(depth);
        if (!result.has_value()) {
            std::cerr << "deterministic REGTEST fixture failed at depth " << depth << '\n';
            return 1;
        }
        std::cout << depth << '|' << result->height << '|' << result->coins << '|' << result->blocks
                  << '|' << result->transactions << '|' << result->merkle_roots << '|'
                  << result->utxos << '|' << result->tip << '|' << result->chainwork << '\n';
    }
    return 0;
}
