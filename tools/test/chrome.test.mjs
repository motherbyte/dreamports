// Tests of how the tools open a page in the browser and wait for it (tools/lib/chrome.mjs), in a real one nobody sees.
// npm run check runs them.
import assert from 'node:assert/strict';
import { rmSync } from 'node:fs';
import { createServer } from 'node:http';
import { join } from 'node:path';
import { after, before, describe, test } from 'node:test';
import { findChrome, go, openChrome } from '../lib/chrome.mjs';
import { LOCAL } from '../lib/paths.mjs';

const hasChrome = () => {
  try {
    findChrome();
    return true;
  } catch {
    return false;
  }
};

const PROFILE = join(LOCAL, 'tmp', `chrome-test-${process.pid}`);
const wait = ms => new Promise(resolve => setTimeout(resolve, ms));
const html = body => ['text/html', `<!doctype html>${body}`];
const once = () => {
  let done;
  const promise = new Promise(resolve => { done = resolve; });
  return { promise, done };
};

// on GitHub's machines, which have a browser, a missing one is an error
describe('a page the tools open', { skip: !process.env.CI && !hasChrome() && 'no browser on this computer' }, () => {
  let server, url, page;
  // each address's answer, some of which wait for something else to happen first
  const answers = {};

  before(async () => {
    server = createServer(async (request, response) => {
      const [type, body] = await answers[request.url]?.() ?? [];
      response.writeHead(type ? 200 : 404, { 'content-type': type ?? 'text/plain' });
      response.end(body ?? 'Nothing here');
    });
    await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
    url = `http://127.0.0.1:${server.address().port}`;
    page = await openChrome({ profile: PROFILE });
  });
  after(async () => {
    await page?.close();
    server.closeAllConnections();
    server.close();
    rmSync(PROFILE, { recursive: true, force: true });
  });

  // a module a page needs, late enough that a tool that didn't wait for the page would be there before it
  const module = async () => {
    await wait(300);
    return ['text/javascript', 'globalThis.ready = location.pathname;'];
  };
  const LATE = '<script type="module" src="/module.js"></script>';
  const ready = () => page.evaluate(`document.readyState + ' ' + globalThis.ready`);

  test('has run its scripts, though the page before finishes loading while it is on its way (#2715)', { timeout: 20000 }, async () => {
    const pictureAsked = once(), nextAsked = once(), beforeLoaded = once();
    Object.assign(answers, {
      '/module.js': module,
      '/before': () => html(`<body onload="fetch('/loaded')"><img src="/picture.svg">`),
      '/picture.svg': async () => {
        pictureAsked.done();
        await nextAsked.promise;
        return ['image/svg+xml', '<svg xmlns="http://www.w3.org/2000/svg"/>'];
      },
      '/loaded': () => {
        beforeLoaded.done();
        return html('');
      },
      '/next': async () => {
        nextAsked.done();
        await beforeLoaded.promise;
        return html(LATE);
      },
    });
    await page.send('Page.navigate', { url: `${url}/before` });
    await pictureAsked.promise;
    await go(page, `${url}/next`);
    assert.equal(await ready(), 'complete /next');
  });

  test('is waited for whole when a frame inside it loads first', { timeout: 20000 }, async () => {
    Object.assign(answers, { '/module.js': module, '/frame': () => html('A frame'), '/around': () => html(`<iframe src="/frame"></iframe>${LATE}`) });
    await go(page, `${url}/around`);
    assert.equal(await ready(), 'complete /around');
  });

  test('is the one the browser ends on, when it sends the browser on as it loads', { timeout: 20000 }, async () => {
    Object.assign(answers, { '/module.js': module, '/sends-on': () => html(`<script>location.replace('/end')</script>${LATE}`), '/end': () => html(LATE) });
    await go(page, `${url}/sends-on`);
    assert.equal(await ready(), 'complete /end');
  });

  test('is still there for an address of a place in it', { timeout: 20000 }, async () => {
    answers['/place'] = () => html('<p id="there">There</p><script>globalThis.ready = "still here"</script>');
    await go(page, `${url}/place`);
    await go(page, `${url}/place#there`);
    assert.equal(await page.evaluate('location.hash + " " + globalThis.ready'), '#there still here');
  });

  test('that can\'t be opened is an error that names it', { timeout: 20000 }, async () => {
    const gone = createServer();
    await new Promise(resolve => gone.listen(0, '127.0.0.1', resolve));
    const nobody = `http://127.0.0.1:${gone.address().port}/`;
    await new Promise(resolve => gone.close(resolve));
    await assert.rejects(go(page, nobody), error => error.message.startsWith(`The browser couldn't open ${nobody}: net::ERR_`));
  });
});
