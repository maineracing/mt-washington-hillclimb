import assert from 'node:assert/strict';
import {once} from 'node:events';
import {mkdtemp, rmdir} from 'node:fs/promises';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {test} from 'node:test';
import {builder,portNumber} from './server.mjs';

test('launcher accepts only ports in range',()=>{
  for(const value of ['', '0', '65536', '1.5', '12x']) assert.throws(()=>portNumber(value));
  assert.equal(portNumber('8150'),8150);
});

test('builder serves the editor and a base catalog without an installed library',async t=>{
  const root=await mkdtemp(join(tmpdir(),'builder-'));
  const server=builder(root);
  t.after(async()=>{
    server.closeAllConnections();
    await new Promise(resolve=>server.close(resolve));
    await rmdir(root);
  });
  server.listen(0,'127.0.0.1');
  await once(server,'listening');
  const request=(path,init)=>fetch('http://127.0.0.1:'+server.address().port+path,init);
  const page=await request('/');
  assert.equal(page.status,200);
  assert.equal(page.headers.get('cache-control'),'no-store');
  assert.match(await page.text(),/app\.mjs/);
  assert.equal((await (await request('/venues.json?v=1')).json()).schema_version,1);
  assert.deepEqual((await (await request('/rallykit.json')).json()).assets,[]);
  assert.equal((await request('/missing')).status,404);
  const post=await request('/',{method:'POST'});
  assert.equal(post.status,405);
  assert.equal(post.headers.get('allow'),'GET');
});
