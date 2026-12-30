// node obs.mjs '<Request>' '<json>' ... : sends requests to the test OBS
import {createHash} from 'crypto';import {readFileSync} from 'fs';
const pw=readFileSync(new URL('../build/qa/password',import.meta.url),'utf8');const h=s=>createHash('sha256').update(s).digest('base64');
const ws=new WebSocket('ws://127.0.0.1:4477');const a=process.argv.slice(2);let i=0;
setTimeout(()=>{console.log('timeout');process.exit(1)},15000);
const next=()=>{if(i>=a.length){ws.close();process.exit(0)}ws.send(JSON.stringify({op:6,d:{requestType:a[i],requestId:''+i,requestData:JSON.parse(a[i+1]||'{}')}}))};
ws.onmessage=e=>{const m=JSON.parse(e.data);
 if(m.op==0)ws.send(JSON.stringify({op:1,d:{rpcVersion:1,eventSubscriptions:0,authentication:h(h(pw+m.d.authentication.salt)+m.d.authentication.challenge)}}));
 if(m.op==2)next();
 if(m.op==7){console.log(m.d.requestType,m.d.requestStatus.result?JSON.stringify(m.d.responseData??'ok').slice(0,3000):JSON.stringify(m.d.requestStatus));i+=2;setTimeout(next,300)}};
