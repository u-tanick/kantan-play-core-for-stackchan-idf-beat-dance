// SPDX-License-Identifier: MIT
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import {test} from 'node:test';
import assert from 'node:assert/strict';

const source = readFileSync(new URL('../docs/sampler-ui/app.js', import.meta.url), 'utf8');
const part = (from, to) => source.slice(source.indexOf(from), source.indexOf(to));
const commands = part('async function waitForCommandApplied(', 'async function showAssignmentProgress(')
  + part('async function sendCommand(', 'async function refresh(');

for (const action of ['loadKit', 'saveKit']) {
  for (const compactStatus of [true, false]) {
    test(action + (compactStatus ? ' checks revision only until complete' : ' supports older firmware'), async () => {
      let polls = 0, snapshots = 0, reused = false;
      const context = {
        PREVIEW:false, state:{kit:{revision:7, compactStatus}},
        status() {}, sleep:async () => {}, refresh:async reuse => { reused = reuse; },
        async request(path) {
          if (path === '/api/sampler/command') return;
          if (path === '/api/sampler/state?kit=1') {
            assert.ok(compactStatus);
            return {json:() => ({revision:++polls === 3 ? 8 : 7})};
          }
          assert.equal(path, '/api/sampler/state');
          if (compactStatus) assert.equal(polls, 3);
          snapshots++;
          return {json:() => ({kit:{revision:8}})};
        },
      };
      await runInNewContext(commands + '\nsendCommand({action:"' + action + '"},true)', context);
      assert.equal(snapshots, 1);
      assert.equal(reused, true);
    });
  }
}
