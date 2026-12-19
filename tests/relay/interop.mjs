import assert from 'node:assert/strict'
import { spawn } from 'node:child_process'
import { withRelay } from './loopback.mjs'
import { getPublicKey,finalizeEvent,verifyEvent } from 'nostr-tools/pure'
import { wrapEvent,unwrapEvent } from 'nostr-tools/nip59'
import * as legacy from 'nostr-tools/nip04'

const privateKey=n=>Uint8Array.from([...Array(31).fill(0),n])
const me=privateKey(1), peer=privateKey(2)
const copies=new Set(), rumors=new Set()
let visits=0,legacyReceived=0
const t=Math.floor(Date.now()/1000)
const sign=(sk,kind,tags=[],content='')=>finalizeEvent({kind,tags,content,created_at:t},sk)
const rumor={kind:14,content:'from nostr-tools 🔑',tags:[['p',getPublicKey(me)]],created_at:t}
const inbound=Array.from({length:2},()=>wrapEvent(rumor,peer,getPublicKey(me)))
inbound.push(wrapEvent({...rumor,created_at:t+1},peer,getPublicKey(me)))
await withRelay(async ({base,wss,cert}) => {
  const main=base+'/main?q=1', inbox=base+'/inbox'
  wss.on('connection',(ws,req)=>{
    if(req.url==='/main?q=1')visits++
    ws.on('message',s=>{
      const [type,id,filter]=JSON.parse(s)
      if(type==='REQ'){
        assert.equal(req.url,'/main?q=1')
        const send=e=>{
          const wire=JSON.stringify(['EVENT',id,e])
          ws.send(wire.slice(0,50),{fin:false})
          ws.ping('hello')
          ws.send(wire.slice(50),{fin:true})
        }
        switch(filter.kinds[0]){
          case 1: send(sign(peer,1,[],String(visits)));break
          case 4:{
            const who=getPublicKey(me)
            const outgoing=text=>legacy.encrypt(peer,who,text)
            const [cipher,encoded]=outgoing('x').split('?iv=')
            const iv=Buffer.from(encoded,'base64')
            iv[15]^=15 // Known fixture with invalid PKCS#7 padding.
            for (const body of [outgoing('legacy reply'),outgoing('a\0b'),cipher+'?iv='+iv.toString('base64')])
              send(sign(peer,4,[['p',who]],body))
            break
          }
          case 1059:inbound.forEach(send);break
          case 10050:{
            const own=filter.authors[0]===getPublicKey(me)
            send(sign(own?me:peer,10050,[['relay',own?main:inbox]]));break
          }
        }
        ws.send(JSON.stringify(['EOSE',id]))
      } else if(type==='EVENT'){
        if(id.kind===4){
          assert.equal(req.url,'/main?q=1')
          assert.ok(verifyEvent(id))
          assert.equal(id.pubkey,getPublicKey(me))
          assert.equal(id.tags[0][1],getPublicKey(peer))
          assert.equal(legacy.decrypt(peer,id.pubkey,id.content),'legacy request')
          ++legacyReceived
          return ws.send(JSON.stringify(['OK',id.id,true,'']))
        }
        assert.equal(id.kind,1059)
        assert.ok(verifyEvent(id))
        const result=unwrapEvent(id,req.url==='/inbox'?peer:me)
        assert.equal(result.content,'from Arduino Nostr 🔑')
        assert.equal(result.pubkey,getPublicKey(me))
        assert.equal(result.tags[0][1],getPublicKey(peer))
        copies.add(req.url);rumors.add(result.id)
        ws.send(JSON.stringify(['OK',id.id,true,'']))
      }
    })
  })
  const test=(url,mode,trust)=>new Promise((resolve,reject)=>{
    const child=spawn(process.argv[2],[cert,url,getPublicKey(peer),mode,trust],{stdio:'inherit'})
    child.once('error',reject)
    child.once('exit',(code,signal)=>code===0?resolve():reject(Error('interop '+mode+' '+code+' '+signal)))
  })
  await test(main,'reject','roots')
  await test(main.replace('localhost','127.0.0.1'),'reject','pem')
  assert.equal(visits,0)
  await test(main,'accept','pem')
  assert.deepEqual(copies,new Set(['/main?q=1','/inbox']))
  assert.equal(rumors.size,1)
  assert.equal(legacyReceived,process.argv[3]==='ON'?1:0)
  assert.equal(visits,1) // A spare connection must leave monitoring on the primary.
})
