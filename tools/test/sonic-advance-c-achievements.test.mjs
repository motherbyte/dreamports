// Verifies Sonic Advance Dreamport in C covers every achievement ID from list.js.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { ACHIEVEMENTS } from '../../games/sonic-advance/src/achievements/list.js';
import { REPO } from '../lib/paths.mjs';

test('Sonic Advance Dreamport in C unlocks all 32 achievement IDs from list.js', () => {
  const source = readFileSync(join(REPO, 'games', 'sonic-advance', 'c', 'src', 'achievements.c'), 'utf8');
  const unlockedInC = new Set([...source.matchAll(/kit_unlock\("([^"]+)"\)/g)].map(match => match[1]));
  const expectedIds = new Set(ACHIEVEMENTS.map(achievement => achievement.id));
  assert.equal(expectedIds.size, 32);
  assert.deepEqual([...unlockedInC].sort(), [...expectedIds].sort());
});
