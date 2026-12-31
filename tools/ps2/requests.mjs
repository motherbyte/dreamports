// What a PlayStation 2 game asks the console's own system for, as the function check answers it (twin.mjs): a system
// call by its number (syscall), interrupts turned off and on (di, ei), a system register read or written (mfc0, mtc0)
// and a line of the caches (cache). The original's side notes each request with what it was given and the memory as it
// was, and gives it a made-up answer (call.cpp); the twin asks through the kit (kit/ps2/c/ps2.h, ee_syscall), and has
// to ask for the same, in the same order, with the same memory, and is given the same answers (twin-worker.mjs).

//
// A call through a register to a function the check has no twin of is answered the same way (#3032): its number is the
// address called, and it's given a0 to a3 and t0 to t3, then f12 to f19, and then where the call is and sp.

/** The kinds of request, in call.cpp's order and the kit's. */
export const REQUEST = { syscall: 0, di: 1, ei: 2, mfc0: 3, mtc0: 4, cache: 5, call: 6 };
/** Which pairs of words of what a call through a register is given say where the call is, and sp. */
export const CALLED_FROM = 16, CALLED_SP = 17;

// The system calls the check answers: those that come back to who made them, and that write nothing in the caller's
// memory, by what the PlayStation 2's free SDK says of each, as [name, how many of its arguments count]. `points` are
// the words the system reads where the first argument points, a structure a game mostly keeps on its stack, so they're
// compared by what they hold and not by where they are; `wide` is an argument of 64 bits. The rest set a call aside:
// those that don't come back, as 4 and 35, those that write where they're told, as 48 and 71, and those nobody has
// written down.
const CALLS = new Map(Object.entries({
  2: ['SetGsCrt', 3], 13: ['SetVTLBRefillHandler', 2], 14: ['SetVCommonHandler', 2], 16: ['AddIntcHandler', 3],
  17: ['RemoveIntcHandler', 2], 18: ['AddDmacHandler', 3], 19: ['RemoveDmacHandler', 2], 20: ['EnableIntc', 1],
  21: ['DisableIntc', 1], 22: ['EnableDmac', 1], 23: ['DisableDmac', 1], 26: ['EnableIntc', 1], 27: ['DisableIntc', 1],
  28: ['EnableDmac', 1], 29: ['DisableDmac', 1],
  // a thread's function, stack, the stack's size, gp and priority
  32: ['CreateThread', 1, { points: () => [4, 8, 12, 16, 20] }],
  33: ['DeleteThread', 1], 34: ['StartThread', 2], 37: ['TerminateThread', 1], 41: ['ChangeThreadPriority', 2],
  42: ['ChangeThreadPriority', 2], 43: ['RotateThreadReadyQueue', 1], 44: ['RotateThreadReadyQueue', 1],
  45: ['ReleaseWaitThread', 1], 46: ['ReleaseWaitThread', 1], 47: ['GetThreadId', 0], 50: ['SleepThread', 0],
  51: ['WakeupThread', 1], 52: ['WakeupThread', 1], 53: ['CancelWakeupThread', 1], 54: ['CancelWakeupThread', 1],
  55: ['SuspendThread', 1], 56: ['SuspendThread', 1], 57: ['ResumeThread', 1], 58: ['ResumeThread', 1],
  62: ['EndOfHeap', 0],
  // a semaphore's most, what it starts with, and its option
  64: ['CreateSema', 1, { points: () => [4, 8, 20] }],
  65: ['DeleteSema', 1], 66: ['SignalSema', 1], 67: ['SignalSema', 1], 68: ['WaitSema', 1], 69: ['PollSema', 1], 70: ['PollSema', 1],
  74: ['SetOsdConfigParam', 1, { points: () => [0] }],
  99: ['GetCop0', 1], 100: ['FlushCache', 1], 104: ['FlushCache', 1], 112: ['GsGetIMR', 0], 113: ['GsPutIMR', 1, { wide: true }],
  115: ['SetVSyncFlag', 2], 116: ['SetSyscall', 2], 118: ['SifDmaStat', 1],
  // each transfer's four words, as many as the second argument says, and one at the least
  119: ['SifSetDma', 2, { points: ([, many]) => Array.from({ length: 4 * Math.min(Math.max(many, 1), 32) }, (_, n) => n * 4) }],
  120: ['SifSetDChain', 0], 121: ['SifSetReg', 2], 122: ['SifGetReg', 1], 126: ['MachineType', 0], 127: ['GetMemorySize', 0],
}).map(([number, [name, takes, more = {}]]) => [Number(number), { name, takes, points: null, wide: false, ...more }]));

/** The numbers of the system calls the check answers, each also below zero, as an interrupt's own code makes it. */
export const ANSWERED = [...CALLS.keys()];

/** What a system call is, { name, takes, points, wide }, by its number, or null for one the check doesn't answer. */
export const systemCall = number => CALLS.get(Math.abs(number | 0)) ?? null;

/** What a request takes, whichever its kind: { takes, points, wide }. */
export function takenBy({ kind, number }) {
  if (kind === REQUEST.syscall) return systemCall(number) ?? { takes: 0, points: null, wide: false };
  return { takes: kind === REQUEST.mtc0 || kind === REQUEST.cache ? 1 : 0, points: null, wide: false };
}

/** Whether another thread, an interrupt's own code or the function called may change memory before the request is over:
 *  any system call, interrupts turned on, and a call through a register. */
export const letsOthersRun = kind => kind === REQUEST.syscall || kind === REQUEST.ei || kind === REQUEST.call;

const word = value => `0x${(Number(value) >>> 0).toString(16).toUpperCase().padStart(8, '0')}`;

/** A request in words, { kind, number, args }, `args` a number for each it was given. */
export function requestText({ kind, number, args = [] }) {
  if (kind === REQUEST.di) return 'interrupts off (di)';
  if (kind === REQUEST.ei) return 'interrupts on (ei)';
  if (kind === REQUEST.mfc0) return `system register ${number}`;
  if (kind === REQUEST.mtc0) return `system register ${number} set to ${word(args[0] ?? 0)}`;
  if (kind === REQUEST.call) return `a call through a pointer to ${word(number)}${args.length ? `, given ${args.map(word).join(', ')}` : ''}`;
  if (kind === REQUEST.cache) return `cache operation ${number} at ${word(args[0] ?? 0)}`;
  const { name = 'a system call', takes } = systemCall(number) ?? { takes: 0 };
  return `${name}(${args.slice(0, takes).map(word).join(', ')}), system call ${number | 0}`;
}

// the opcodes of the system's registers and of its caches
const SYSTEM = 0x10, CACHE = 0x2F;

/** Which request an instruction of the EE's makes, { kind, number }, a system call's number null as it's in v1, or null
 *  for one that makes none. `kind` is null for one of the system's own that the check doesn't answer, as a return
 *  from an exception or a change to its table of pages. */
export function requestOf(instruction) {
  const opcode = instruction >>> 26, field = (instruction >>> 21) & 31;
  if (opcode === 0 && (instruction & 0x3F) === 0x0C) return { kind: REQUEST.syscall, number: null };
  if (opcode === CACHE) return { kind: REQUEST.cache, number: (instruction >>> 16) & 31 };
  if (opcode !== SYSTEM) return null;
  if (instruction === 0x42000039) return { kind: REQUEST.di, number: 0 };
  if (instruction === 0x42000038) return { kind: REQUEST.ei, number: 0 };
  if ((field === 0 || field === 4) && !(instruction & 0x7FF)) return { kind: field ? REQUEST.mtc0 : REQUEST.mfc0, number: (instruction >>> 11) & 31 };
  return { kind: null, number: null };
}
