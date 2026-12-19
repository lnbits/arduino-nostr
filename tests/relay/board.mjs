// Synthetic interoperability and qualification workload. Run only on the development LAN.
// All traffic is ephemeral and unrelated to production identities.
import {createServer} from 'node:https'
import {readFileSync} from 'node:fs'
import {randomBytes} from 'node:crypto'
import {Duplex} from 'node:stream'
import {WebSocketServer} from 'ws'
import {finalizeEvent,getPublicKey,verifyEvent} from 'nostr-tools/pure'
import {wrapEvent,unwrapEvent} from 'nostr-tools/nip59'
const host=readFileSync('.local/host','utf8').trim()
const port=18444
// Diagnostic mode only. After verifying one sender copy, withhold its OK so
// the board must handle DeliveryUnknown and continue the rest of the workload.
let omitSenderAck=process.argv.includes('--omit-first-sender-ack')
const base='wss://'+host+':'+port
const sk=n=>Uint8Array.from([...Array(31).fill(0),n])
const device=sk(1), peer=sk(2)
const pub=getPublicKey(device)
const tls=createServer({key:readFileSync('.local/lab.key'),cert:readFileSync('.local/lab.pem')})
const server=new WebSocketServer({noServer:true,perMessageDeflate:false,maxPayload:65536})
// Spread simultaneous bursts over the LAN. Operate beneath ws so single-frame
// tests stay single frames. Socket writes, including pings, retain their order.
function pacedSocket(socket){
  socket.setNoDelay(true)
  socket.setTimeout(0)
  function write(data,encoding,done){
    let offset=0
    function next(){
      if(stream.destroyed)return done(new Error('connection closed'))
      const chunk=data.subarray(offset,offset+1360)
      offset+=chunk.length
      socket.write(chunk,err=>{
        if(err || offset===data.length || stream.destroyed)return done(err)
        setTimeout(next,32)
      })
    }
    next()
  }
  const stream=new Duplex({
    read(){socket.resume()},
    write,
    writev(parts,done){write(Buffer.concat(parts.map(p=>p.chunk)),null,done)},
    final(done){socket.end(done)},
    destroy(err,done){socket.destroy();done(err)}
  })
  socket.on('data',chunk=>{if(!stream.push(chunk))socket.pause()})
  socket.once('end',()=>stream.push(null))
  socket.once('error',err=>stream.destroy(err))
  socket.once('close',()=>stream.destroy())
  return stream
}
tls.on('upgrade',(req,socket,head)=>{
  server.handleUpgrade(req,pacedSocket(socket),head,ws=>server.emit('connection',ws,req))
})
const now=()=>Math.floor(Date.now()/1000)
// Rewrapping the same rumor after a reconnect should not deliver it twice.
const originalTime=now()
const cycle=18000
function nextCycle(minDelay=0){
  const delay=cycle-(Date.now()%cycle)
  return delay<minDelay ? delay+cycle : delay
}
// The isolated lab clock starts at build time. Align notes to the signed device
// time so a slow flash cannot make every event look future-dated to its cursor.
const deviceOffset=new Map()
const sign=(secret,kind,tags=[],content='',created_at=now())=>finalizeEvent({kind,tags,content,created_at},secret)
const log=(...items)=>console.log(new Date().toISOString(),...items)
let sequence=0
server.on('connection',(ws,req)=>{
  if(!/^\/(psram|standard)\/(0|1|2|inbox|backup)$/.test(req.url)){ws.close();return}
  const [,profile,path]=req.url.split('/')
  const root=base+'/'+profile
  const address=base+req.url
  const cap=profile==='psram'?32768:8192
  const challenge=randomBytes(24).toString('hex')
  const tasks=new Set(),subscriptions=new Map()
  let authenticated=false,fragment=false,closing=false
  const delayed=[]
  // A TCP write can complete long before the board drains its TLS records.
  // Keep the same schedule but queue descriptions rather than large frames.
  const pending=[]
  let current=null,completed=0,peakQueue=0,maxDelay=0
  const later=(ms,fn)=>{
    const t=setTimeout(()=>{tasks.delete(t);if(ws.readyState===1)fn()},ms)
    tasks.add(t)
  }
  const send=s=>{
    if(fragment){if(delayed.length>=12)return ws.terminate();delayed.push(s)}
    else ws.send(s)
  }
  const reply=(...fields)=>send(JSON.stringify(fields))
  // An enqueue or a timer cannot prove the client has read a receipt. Flush any
  // interrupted note, send OK, then require a pong for a fresh, ordered probe.
  const probe=randomBytes(12)
  function confirmReceipt(){
    if(fragment)return later(100,confirmReceipt)
    ws.ping(probe)
    later(1000,confirmReceipt)
  }
  ws.on('pong',data=>{
    if(!closing && current && data.equals(current.token)){
      const ms=Date.now()-current.start
      maxDelay=Math.max(maxDelay,ms)
      ++completed
      if(ms>=4000 || completed%100===0)
        log('note timing',req.url,'bytes',current.size,'ms',ms,'waiting',pending.length)
      current=null
      while(!current && pending.length)sendNote(...pending.shift())
      return
    }
    if(!closing || !data.equals(probe))return
    log('planned close after pong',req.url)
    ws.terminate()
  })
  ws.on('error',()=>ws.terminate())
  ws.on('close',()=>{
    for(const t of tasks)clearTimeout(t)
    log('closed',req.url,'notes',completed,'maxMs',maxDelay,'peakQueue',peakQueue)
  })
  log('open',req.url)
  if(path==='0')reply('AUTH',challenge)
  function sendNote(id,n,split=false){
    if(closing || !subscriptions.has(id))return
    if(current){
      if(pending.length>=14){
        log('fixture backlog exceeded',req.url)
        return ws.terminate()
      }
      pending.push([id,n,split])
      peakQueue=Math.max(peakQueue,pending.length)
      return
    }
    current={token:randomBytes(12),start:Date.now(),size:n}
    const markEnd=()=>{if(!closing)ws.ping(current.token)}
    const wrap=e=>JSON.stringify(['EVENT',id,e])
    const room=n-Buffer.byteLength(wrap(sign(peer,1)))
    const created=now()-(deviceOffset.get(profile)??120)
    const packet=wrap(sign(peer,1,[],String(++sequence).padEnd(room,'a'),created))
    if(Buffer.byteLength(packet)!==n)throw Error('wrong fixture size')
    if(split){
      fragment=true
      const cut=n===cap?n:Math.floor(n*0.6)
      ws.send(packet.slice(0,cut),{fin:false})
      ws.ping('lab')
      // Leave enough time for three full TLS transfers before releasing any
      // maximum-size message. The next frame starts 3.3 seconds after this one.
      later(n===cap?2600:1300,()=>{
        ws.send(packet.slice(cut),{fin:true})
        fragment=false
        while(delayed.length)ws.send(delayed.shift())
        markEnd()
      })
    }else {
      send(packet)
      markEnd()
    }
  }
  function traffic(id){
    if(!subscriptions.has(id))return
    // One limit and one oversize frame per cycle, alternating fragmentation.
    // Stagger the shared-pool profile except during the deliberate overlap.
    const offset=profile==='standard'&&path!=='0'?2600:0
    later(offset,()=>sendNote(id,cap))
    later(5000,()=>sendNote(id,cap,true))
    const stagger=offset?1600:0
    later(8300+stagger,()=>sendNote(id,cap+1,true))
    later(11500,()=>sendNote(id,cap+1))
    later(12100,()=>sendNote(id,480))
    later(12600+stagger/2,()=>sendNote(id,cap-1))
    later(14600+stagger,()=>sendNote(id,cap-1,true))
    // Stay in phase after an inbox temporarily borrows one of the sockets.
    later(nextCycle(cycle/2),()=>traffic(id))
  }
  ws.on('message',buf=>{
    try{
      const [cmd,id,f]=JSON.parse(buf)
      if(cmd==='AUTH'){
        authenticated=path==='0'&&id.kind===22242&&verifyEvent(id)&&id.pubkey===pub&&
          id.tags.some(([n,v])=>n==='relay'&&v===address)&&id.tags.some(([n,v])=>n==='challenge'&&v===challenge)
        if(authenticated)deviceOffset.set(profile,now()-id.created_at+2)
        log('authentication',req.url,authenticated)
        return reply('OK',id.id,authenticated,'')
      }
      if(cmd==='CLOSE')return subscriptions.delete(id)
      if(cmd==='EVENT'){
        let ok=verifyEvent(id)
        if(id.kind===1059){
          const who=path==='inbox'?peer:device
          const rumor=unwrapEvent(id,who)
          ok=ok&&rumor.kind===14&&rumor.pubkey===pub&&rumor.content==='board to nostr-tools'&&
            rumor.tags.some(([name,val])=>name==='p'&&val===getPublicKey(peer))&&
            (path==='inbox'||path==='0')
          log('private copy',req.url,ok)
          if(ok && path==='0' && omitSenderAck){
            omitSenderAck=false
            log('intentionally withheld sender acknowledgement',req.url)
            return
          }
        }else ok=ok&&id.kind===1&&id.pubkey===pub&&path!=='inbox'
        reply('OK',id.id,ok,ok?'':'invalid: fixture check')
        if(ok && id.kind===1 && id.content==='lab switch' && (path==='1'||path==='backup')){
          closing=true
          confirmReceipt()
        }
        return
      }
      if(cmd!=='REQ'||path==='inbox')return
      if(path==='0'&&!authenticated)return reply('CLOSED',id,'auth-required: authentication needed')
      const fresh=!subscriptions.has(id)
      subscriptions.set(id,f)
      switch(f.kinds[0]){
        case 1:
          if(f.since)log('catch-up',req.url,'limit',f.limit)
          sendNote(id,480)
          if(fresh)later(nextCycle(),()=>traffic(id))
          break
        case 10050:{
          const own=f.authors[0]===pub
          reply('EVENT',id,sign(own?device:peer,10050,[['relay',root+(own?'/0':'/inbox')]]))
          break
        }
        case 1059:{
          if(path==='0'){
            const msg={kind:14,content:'nostr-tools to board',tags:[['p',pub]],created_at:originalTime}
            for(let j=0;j<2;j++)reply('EVENT',id,wrapEvent(msg,peer,pub))
          }
          break
        }
      }
      reply('EOSE',id)
    }catch(err){log('invalid message',req.url,err.name);ws.close(1007)}
  })
})
tls.listen(port,host,()=>log('ready',base))
