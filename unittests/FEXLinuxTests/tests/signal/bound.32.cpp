#include "invalid_util.h"

#include <catch2/catch_test_macros.hpp>

#include <signal.h>
#include <stdint.h>

extern "C" void BoundInstruction();

#pragma GCC diagnostic ignored "-Wattributes" // Suppress warning in case control-flow checks aren't enabled
__attribute__((naked, nocf_check)) static void OutOfRangeBound() {
  __asm volatile(R"(
  sub esp, 8;
  mov dword ptr [esp], -5;
  mov dword ptr [esp + 4], 8;
  mov eax, 9;
  BoundInstruction:
  bound eax, [esp];
  add esp, 8;
  ret;
  )");
}

unsigned long EXPECTED_RIP = reinterpret_cast<unsigned long>(&BoundInstruction);
constexpr int EXPECTED_TRAPNO = 5;
constexpr int EXPECTED_ERR = 0;
constexpr int EXPECTED_SIGNAL = SIGSEGV;

TEST_CASE("Signals: BOUND out of range") {
  // The fault leaves EIP on the instruction, skip over it.
  capturing_handler_skip = 3;
  struct sigaction act {};
  act.sa_sigaction = CapturingHandler;
  act.sa_flags = SA_SIGINFO;
  sigaction(SIGSEGV, &act, nullptr);
  sigaction(SIGTRAP, &act, nullptr);
  sigaction(SIGILL, &act, nullptr);

  OutOfRangeBound();

  REQUIRE(from_handler.has_value());
  CHECK(from_handler->mctx.gregs[REG_EIP] == EXPECTED_RIP);
  CHECK(from_handler->mctx.gregs[REG_TRAPNO] == EXPECTED_TRAPNO);
  CHECK(from_handler->mctx.gregs[REG_ERR] == EXPECTED_ERR);
  CHECK(from_handler->signal == EXPECTED_SIGNAL);
}
