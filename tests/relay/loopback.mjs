import { execFileSync } from 'node:child_process'
import { mkdtempSync, readFileSync, rmSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { createServer } from 'node:https'
import { WebSocketServer } from 'ws'

// A new local CA and an ephemeral loopback port for each test.
export async function withRelay(test) {
  const dir = mkdtempSync(join(tmpdir(), 'nostr-test-'))
  const cert = join(dir, 'test.pem'), key = join(dir, 'test.key')
  try {
    execFileSync(process.env.OPENSSL || 'openssl', [
      'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
      '-keyout', key, '-out', cert, '-subj', '/CN=localhost',
      '-addext', 'subjectAltName=DNS:localhost'
    ], {stdio: 'ignore'})
    const tls = createServer({key: readFileSync(key), cert: readFileSync(cert)})
    const wss = new WebSocketServer({server: tls, perMessageDeflate: false})
    try {
      await new Promise((resolve, reject) => tls.on('error', reject).listen(0, '127.0.0.1', resolve))
      const port = tls.address().port
      // Stop accepting connections on the private loopback port. Leave the
      // computer's actual network interfaces and the hardware lab alone.
      const offline = async ms => {
        await new Promise((resolve, reject) => tls.close(err => err ? reject(err) : resolve()))
        await new Promise(resolve => setTimeout(resolve, ms))
        await new Promise((resolve, reject) => tls.once('error', reject).listen(port, '127.0.0.1', resolve))
      }
      await test({base: 'wss://localhost:' + port, wss, cert, offline})
    } finally {
      for (const ws of wss.clients) ws.terminate()
      wss.close()
      tls.close()
    }
  } finally {
    rmSync(dir, {recursive: true, force: true})
  }
}
