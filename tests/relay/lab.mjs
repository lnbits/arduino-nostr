// A closed, synthetic test fixture. It never proxies events or writes payloads to disk.
import { createServer } from 'node:https'
import { readFileSync } from 'node:fs'
import { WebSocketServer } from 'ws'
import { finalizeEvent, generateSecretKey, verifyEvent } from 'nostr-tools/pure'

const root = process.env.LAB_DIR ?? '.local'
const host = process.argv[2] ?? '127.0.0.1'
const port = Number(process.argv[3] ?? 18443)
const tls = createServer({ key: readFileSync(root+'/lab.key'), cert: readFileSync(root+'/lab.pem') })
const server = new WebSocketServer({server:tls, perMessageDeflate:false, maxPayload:131072})
const sk = generateSecretKey()
let clients = 0, seq = 0
function note(sub, n) {
  const event = {kind:1,tags:[],content:'',created_at:Math.floor(Date.now()/1000)}
  const form = () => JSON.stringify(['EVENT',sub,finalizeEvent({...event},sk)])
  event.content = String(++seq).padEnd(n-Buffer.byteLength(form()),'x')
  return form()
}
server.on('connection',(ws,req)=>{
  console.log('open',++clients,req.url)
  const tasks = new Set()
  function later(fn,ms) {
    const t = setTimeout(()=>{tasks.delete(t); if(ws.readyState===1)fn()},ms)
    tasks.add(t)
  }
  ws.on('close',()=>{ for(const t of tasks)clearTimeout(t); console.log('close',--clients) })
  ws.on('error',()=>ws.terminate())
  let current, fragment=false
  const queue=[]
  function send(text){
    if(fragment)queue.push(text)
    else ws.send(text)
  }
  ws.on('message',buf=>{
    let message
    try { message=JSON.parse(buf) } catch { return ws.close(1007) }
    const [type,id] = message
    if(type==='EVENT'||type==='AUTH'){
      const valid=verifyEvent(id)
      console.log('publish',valid); return send(JSON.stringify(['OK',id.id,valid,valid?'':'invalid: signature']))
    }
    if(type!=='REQ'||typeof id!=='string'||id===current)return
    current=id
    send(note(id,768))
    send(JSON.stringify(['EOSE',id]))
    const cap=req.url.includes('standard')?8192:32768
    const sizes=[cap-1,cap,cap+1]
    function cycle(){
      sizes.forEach((n,i)=>later(()=>send(note(id,n)),i*1100))
      sizes.forEach((n,i)=>later(()=>{
        const s=note(id,n)
        const cut = n === cap ? n : n-600
        fragment=true
        ws.send(s.slice(0,cut),{fin:false})
        ws.ping('test')
        later(()=>{
          ws.send(s.slice(cut),{fin:true})
          fragment=false
          while(queue.length)ws.send(queue.shift())
        },850)
      },4000+i*1300))
      later(()=>send(note(id,900)),8300)
      if(req.url.includes('stall')) {
        later(()=>ws.send('["EVENT",',{fin:false}),9000)
      } else if(req.url.includes('reset')) {
        later(()=>ws.terminate(),9200)
      } else later(cycle,10000)
    }
    later(cycle,1600)
  })
})
tls.listen(port,host,()=>console.log('lab listening',host,port))
