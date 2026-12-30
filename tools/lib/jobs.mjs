// How many compilers a build runs at once: no more than the processor has room for, than memory can hold, or than make it
// much faster. Each takes a few hundred megabytes, and a build with every thread going can ask for gigabytes it won't be given.

import { hardwareJobs } from './at-once.mjs';

const MOST = 8;
const MEMORY_EACH = 300 * 1024 * 1024;

export const buildJobs = () => hardwareJobs({
  max: MOST,
  bytesEach: MEMORY_EACH,
  bytesKept: 600 * 1024 * 1024,
  envVar: 'DP_BUILD_JOBS',
});
