// Local command-line adapter for the separately built John-K/pspdecrypt tool.
// Not linked to the game runtime. See external/pspdecrypt/LICENSE.TXT and
// the upstream PrxDecrypter/libkirk file notices for those components.
#include "PrxDecrypter.h"
extern "C" {
#include "libkirk/kirk_engine.h"
}
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>
int main(int argc, char **argv) {
    if (argc != 3) { std::cerr << "usage: decrypt-prx input output\n"; return 2; }
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) return 3;
    std::vector<u8> bytes((std::istreambuf_iterator<char>(in)), {});
    size_t offset = 0;
    if (bytes.size() >= 8 && std::memcmp(bytes.data(), "~SCE", 4) == 0) {
        u32 headerSize; std::memcpy(&headerSize, bytes.data()+4, 4); offset = headerSize;
    }
    if (offset > bytes.size() || bytes.size()-offset < 0x150 ||
        std::memcmp(bytes.data()+offset, "~PSP", 4) != 0) return 4;
    std::vector<u8> out(bytes.size()-offset);
    kirk_init();
    int size = pspDecryptPRX(bytes.data()+offset, out.data(), static_cast<u32>(out.size()));
    if (size <= 0 || static_cast<size_t>(size) > out.size()) {
        std::cerr << "PRX decrypt failed: " << size << '\n'; return 5;
    }
    std::ofstream file(argv[2], std::ios::binary);
    file.write(reinterpret_cast<char *>(out.data()), size);
    if (!file) return 6;
    std::cout << "Decrypted payload: " << size << " bytes (may require decompression)\n";
}
