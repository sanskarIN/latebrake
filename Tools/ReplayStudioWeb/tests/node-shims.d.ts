// Type surface for the built-in Node test runner. No external runtime dependency.
declare module 'node:test' {
  export function test(name: string, callback: () => void | Promise<void>): void;
}
declare module 'node:assert/strict' {
  const assert: {
    equal(actual: unknown, expected: unknown, message?: string): void;
    deepEqual(actual: unknown, expected: unknown, message?: string): void;
    notEqual(actual: unknown, expected: unknown, message?: string): void;
    ok(value: unknown, message?: string): void;
    throws(action: () => unknown, expected?: unknown): void;
    doesNotThrow(action: () => unknown, message?: string): void;
    match(value: string, pattern: RegExp): void;
  };
  export default assert;
}
