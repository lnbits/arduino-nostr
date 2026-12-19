import { execFile } from 'node:child_process'
import { promisify } from 'node:util'
import { withRelay } from './loopback.mjs'

await withRelay(async ({base, cert}) => {
  const port = new URL(base).port
  await promisify(execFile)(process.argv[2], [cert, port])
})
