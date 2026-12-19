import assert from 'node:assert/strict'
import { spawn } from 'node:child_process'
import { once } from 'node:events'
import { finalizeEvent, getPublicKey, verifyEvent } from 'nostr-tools/pure'
import { unwrapEvent } from 'nostr-tools/nip59'
import { withRelay } from './loopback.mjs'

const keys = [1, 2].map(n => Uint8Array.from([...Array(31).fill(0), n]))
const [sender, recipient] = keys.map(key => getPublicKey(key))
const paths = ['/sender', '/recipient']

await withRelay(async ({base, wss, cert}) => {
  const lookups = [0, 0]
  const copies = []
  wss.on('connection', (socket, req) => {
    const send = (...parts) => socket.send(JSON.stringify(parts))
    socket.on('message', raw => {
      const [type, value, filter] = JSON.parse(raw)
      if (type === 'CLOSE') return
      if (type === 'REQ') {
        assert.equal(req.url, paths[0])
        if (filter.kinds[0] === 10050) {
          const i = [sender, recipient].indexOf(filter.authors[0])
          assert.notEqual(i, -1)
          const attempt = ++lookups[i]
          const missingInbox = (attempt === 2 && i === 1) || (attempt === 4 && i === 0)
          if (!missingInbox) {
            send('EVENT', value, finalizeEvent({
              kind: 10050, tags: [['relay', base + paths[i]]], content: '',
              created_at: Math.floor(Date.now() / 1000)
            }, keys[i]))
          }
        } else {
          assert.equal(filter.kinds[0], 1059)
        }
        send('EOSE', value)
        return
      }
      assert.equal(type, 'EVENT')
      assert.equal(value.kind, 1059)
      assert.ok(verifyEvent(value))
      const i = paths.indexOf(req.url)
      assert.notEqual(i, -1)
      const rumor = unwrapEvent(value, keys[i])
      assert.equal(rumor.pubkey, sender)
      assert.equal(rumor.tags[0][1], recipient)
      assert.equal(rumor.content, 'Test message')
      const attempt = lookups[i]
      copies.push(attempt + req.url)
      if (attempt === 1 && i === 0) return // Accepted, but the sender OK never arrives.
      const reject = attempt === 3 && i === 1
      send('OK', value.id, !reject, reject ? 'blocked: test' : '')
    })
  })
  const child = spawn(process.argv[2], [base + paths[0], recipient], {
    stdio: 'inherit', env: {...process.env, SSL_CERT_FILE: cert}
  })
  const [code, signal] = await once(child, 'exit')
  assert.equal(code, 0, signal || 'PrivateMessages exited with an error')
  assert.deepEqual(lookups, [5, 5])
  assert.deepEqual(copies, [
    '1/recipient', '1/sender', '3/recipient', '3/sender', '4/recipient',
    '5/recipient', '5/sender'
  ])
})
