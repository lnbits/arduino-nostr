import assert from 'node:assert/strict'
import { spawn } from 'node:child_process'
import { finalizeEvent, getPublicKey, verifyEvent } from 'nostr-tools/pure'
import { v2 } from 'nostr-tools/nip44'
import { withRelay } from './loopback.mjs'

const secrets = [1, 2].map(n => Uint8Array.from([...Array(31).fill(0), n]))
const keys = secrets.map(sk => getPublicKey(sk))
const kind = 24981
const outages = Number(process.argv[3] || 0)
const downtime = Number(process.argv[4] || 0)
const silent = process.argv[5] === 'silent'

await withRelay(async ({base, wss, cert, offline}) => {
  const subscriptions = new Map()
  const payloads = [new Set(), new Set()]
  const drained = new Set()
  const held = []
  let paused = silent
  let cuts = 0
  let restart
  let downSince
  const send = (i, event) => {
    const {socket, id} = subscriptions.get(i)
    socket.send(JSON.stringify(['EVENT', id, event]))
  }
  wss.on('connection', (socket, req) => {
    const i = ['/1', '/2'].indexOf(req.url)
    assert.notEqual(i, -1)
    if (downSince !== undefined) {
      const elapsed = Math.round(performance.now() - downSince)
      assert.ok(elapsed >= downtime)
      console.log('Board', i + 1, 'reconnected after', elapsed, 'ms')
    }
    const other = 1 - i
    socket.on('pong', token => {
      if (token.toString() !== 'cut-' + cuts) return
      assert.equal(subscriptions.get(i).socket, socket)
      drained.add(i)
      if (drained.size < 2) return
      // Both sketches have consumed the other device's reading. Drop the
      // sockets without sending either OK. The delivery result is uncertain.
      ++cuts
      for (const sub of subscriptions.values()) sub.socket.terminate()
      if (downtime) {
        downSince = performance.now()
        restart = offline(downtime)
      }
      subscriptions.clear()
      drained.clear()
    })
    socket.on('message', raw => {
      const [type, value, filter] = JSON.parse(raw)
      if (type === 'REQ') {
        assert.deepEqual(filter, {kinds: [kind], authors: [keys[other]], '#p': [keys[i]], limit: 0})
        assert.ok(!subscriptions.has(i))
        subscriptions.set(i, {socket, id: value})
        socket.send(JSON.stringify(['EOSE', value]))
        if (subscriptions.size === 2) {
          for (const board of [0, 1]) {
            // Valid signatures, but one event has the wrong author and the
            // other has the wrong recipient. Neither should reach onReading.
            for (const key of [board, 1 - board]) {
              send(board, finalizeEvent({
                kind, tags: [['p', keys[key]]], content: 'wrong peer',
                created_at: Math.floor(Date.now() / 1000)
              }, secrets[key]))
            }
          }
        }
        return
      }
      assert.equal(type, 'EVENT')
      const event = value
      assert.ok(verifyEvent(event))
      assert.equal(event.kind, kind)
      assert.equal(event.pubkey, keys[i])
      assert.deepEqual(event.tags, [['p', keys[other]]])
      const shared = v2.utils.getConversationKey(secrets[other], keys[i])
      const expected = 'uptime=48s rssi=' + (i === 0 ? '-54' : '-61') + 'dBm heap=82144B'
      assert.equal(v2.decrypt(event.content, shared), expected)
      assert.ok(!payloads[i].has(event.content), 'unexpected replay of an earlier sample')
      payloads[i].add(event.content)
      const deliver = () => {
        send(other, event)
        send(other, event)
      }
      const acknowledge = () => socket.send(JSON.stringify(['OK', event.id, true, '']))
      if (paused) {
        // Leave Wi-Fi, TCP and TLS up. Suppress application traffic beyond
        // the 15-second confirmation deadline, then deliver stale OKs first.
        held.push({deliver, acknowledge})
        if (held.length === 2) {
          setTimeout(() => {
            assert.deepEqual(payloads.map(set => set.size), [2, 2])
            for (const old of held.slice(0, 2)) {
              old.deliver()
              old.acknowledge()
            }
            setTimeout(() => {
              // A late OK cannot retire a different in-flight reading.
              assert.equal(held.length, 4)
              paused = false
              for (const fresh of held.slice(2)) {
                fresh.deliver()
                fresh.acknowledge()
              }
            }, 200)
          }, 16500)
        }
        return
      }
      deliver()
      if (!silent && cuts < outages) {
        assert.equal(payloads[i].size, cuts + 1)
        if (payloads[other].size === cuts + 1) {
          for (const sub of subscriptions.values()) sub.socket.ping('cut-' + cuts)
        }
        return
      }
      acknowledge()
    })
  })
  const run = i => new Promise((resolve, reject) => {
    const n = String(i + 1)
    const child = spawn(process.argv[2], [base + '/' + n, n, keys[1 - i], String(outages), String(downtime), silent ? 'silent' : 'cut'], {
      stdio: 'inherit', env: {...process.env, SSL_CERT_FILE: cert}
    })
    child.once('error', reject)
    child.once('exit', (code, signal) =>
      code === 0 ? resolve() : reject(Error('Board ' + n + ' exited ' + code + ' ' + signal)))
  })
  await Promise.all([run(0), run(1)])
  // Repeat the same reading without reusing the encrypted payload.
  if (downtime) {
    assert.ok(restart)
    await restart
  }
  assert.equal(cuts, silent ? 0 : outages)
  assert.equal(paused, false)
  assert.deepEqual(payloads.map(set => set.size), [outages + 2, outages + 2])
})
