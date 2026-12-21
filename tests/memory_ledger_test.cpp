#include "memory_ledger.h"

#include <iostream>
#include <utility>

using namespace doodle::memory;

int main() {
    MemoryLedger ledger;
    const auto firmware = Owner::system();
    const auto jogoA = Owner::game("quadrado");
    const auto jogoB = Owner::game("doo-craft");

    auto firmwareState = ledger.track(firmware, Category::Runtime, 2048);
    auto gameState = ledger.track(jogoA, Category::Runtime, 12 * 1024 * 1024);
    auto gameMedia = ledger.track(jogoA, Category::Media, 3 * 1024 * 1024);
    if (ledger.usage(firmware, Category::Runtime).currentBytes != 2048) return 1;
    if (ledger.usage(jogoA, Category::Runtime).currentBytes != 12 * 1024 * 1024) return 2;
    if (ledger.usage(jogoA, Category::Media).currentBytes != 3 * 1024 * 1024) return 3;
    if (ledger.usage(jogoB, Category::Runtime).currentBytes != 0) return 4;

    gameState.resize(15 * 1024 * 1024);
    if (ledger.usage(jogoA, Category::Runtime).peakBytes != 15 * 1024 * 1024) return 5;
    gameState.resize(8 * 1024 * 1024);
    if (ledger.usage(jogoA, Category::Runtime).currentBytes != 8 * 1024 * 1024) return 6;

    auto movedMedia = std::move(gameMedia);
    if (gameMedia || !movedMedia) return 7;
    movedMedia.release();
    if (ledger.usage(jogoA, Category::Media).currentBytes != 0) return 8;
    if (ledger.usage(jogoA, Category::Media).peakBytes != 3 * 1024 * 1024) return 9;

    gameState.release();
    firmwareState.release();
    const auto report = ledger.snapshot();
    if (report.size() != 3) return 10;
    if (ledger.usage(jogoA, Category::Runtime).currentBytes != 0) return 11;
    if (ledger.usage(jogoA, Category::Runtime).peakBytes != 15 * 1024 * 1024) return 12;

    bool emptyGameRejected = false;
    try { (void)Owner::game(""); }
    catch (const std::invalid_argument&) { emptyGameRejected = true; }
    if (!emptyGameRejected) return 13;
    std::cout << "memory_ledger_test: ok\n";
    return 0;
}
