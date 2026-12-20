const $=id=>document.getElementById(id), c=$('track').getContext('2d');
const rect=(x,y,w,h,color)=>{c.fillStyle=color;c.fillRect(Math.round(x),Math.round(y),Math.round(w),Math.round(h))};
const paper='#fff',ink='#192725';
function oval(x,y,r,col){
 c.fillStyle=col;c.beginPath();c.arc(x,y,r,0,Math.PI*2);c.fill();
}
let state={playerPos:0,botPos:0},ws;
function car(pos,y,bot){
 const x=19+Math.round(Math.min(1,pos/1000)*497);
 c.save();c.translate(x,y);
 const [paint,light,dark]=bot?['#167359','#60ad85','#103d32']:['#db208d','#ff539b','#7c1d3d'];
 const r=rect;
 r(0,-17,77,14,ink);r(3,-21,56,6,paint);
 for(let i=0;i<10;i++){
  const l=bot?5+i*.6:8+i*1.6,right=61-i*1.57;
  r(l,-19-i,right-l,1,paint);
  if(i<8)r(l+4,-19-i,right-l-7,1,'#1e3534');
 }
 r(bot?11:22,-29,26,1,light);
 r(33,-26,3,8,paint);r(38,-25,7,1,'#75a09c');r(40,-24,8,1,'#4d6c6d');
 r(0,-18,71,12,paint);r(60,-17,16,11,paint);r(73,-15,8,9,paint);
 r(1,-19,63,2,light);r(65,-17,10,2,light);r(2,-8,78,4,dark);
 r(1,-12,78,3,paper);r(25,-6,32,1,light);r(0,-6,7,2,ink);
 if(!bot){r(1,-24,14,3,dark);r(4,-22,3,5,paint);r(0,-24,15,1,light)}
 r(0,-16,8,4,'#8b2013');r(0,-15,6,2,'#ff8e4a');r(75,-14,6,3,'#fff6b8');
 r(31,-16,4,1,ink);r(50,-20,5,3,dark);r(74,-6,9,2,ink);
 r(36,-17,13,12,paper);
 const digits=['111101101101111','010110010010111','111001111100111'];
 for(const [j,n] of [0,bot?2:1].entries())for(let i=0;i<15;i++){
  if(digits[n][i]==='1')r(39+j*4+i%3,-14+Math.floor(i/3),1,1,ink);
 }
 for(const a of [16,64]){
  for(const [radius,col] of [[10,dark],[9,'#171e1c'],[6,'#ddd1ad'],[5,'#56584e'],[2,'#e2cb8e']])oval(a,-5,radius,col);
  for(let i=0;i<5;i++){
   const angle=i*2*Math.PI/5+pos/5;
   r(a+3.6*Math.cos(angle),-5+3.6*Math.sin(angle),2,2,paper);
  }
 }
 c.restore();
}
function draw(){
 c.clearRect(0,0,640,144);
 for(let x=0;x<640;x+=24)rect(x,72,12,1,'#ccc');
 for(let j=0;j<24;j++)rect(600+j%2*6,j*6,6,6,ink);
 car(state.playerPos,48,false);
 car(state.botPos,120,true);
}
function connect(){
 ws=new WebSocket('ws://127.0.0.1:8080');
 ws.onopen=()=>{$('online').textContent='Сервер в сети';$('go').disabled=false};
 ws.onclose=()=>{
  $('online').textContent='Запусти race_server.exe';
  $('go').disabled=true;state.running=false;$('go').textContent='Старт';
  setTimeout(connect,2000);
 };
 ws.onmessage=e=>{
  state=JSON.parse(e.data);
  $('you').textContent=Math.min(1000,Math.floor(state.playerPos))+' м';
  $('bot').textContent=Math.min(1000,Math.floor(state.botPos))+' м';
  $('needle').style.left=state.marker*5+'%';
  const caption=state.running?'Ускорить':'Ещё заезд';
  if($('go').textContent!==caption)$('go').textContent=caption;
  $('result').textContent=state.running?'':state.winner==='player'?'Ты победил!':'Бот победил';
  draw();
 };
}
function action(){
 if(ws.readyState!==1)return;
 if(!state.running){
  ws.send(JSON.stringify({start:true,difficulty:+$('diff').value}));
  $('info').textContent='Лови момент!';
 }else{
  ws.send(JSON.stringify({press:true}));
  const delta=Math.abs(state.marker-10);
  $('info').textContent=delta<=2?'Идеально!':delta<=4?'Хорошо':'Мимо!';
 }
}
$('go').onclick=action;
$('diff').onchange=()=>{
 const select=$('diff');
 if(state.running&&ws.readyState===1)ws.send(JSON.stringify({difficulty:+select.value}));
 $('info').textContent='Сложность: '+select.selectedOptions[0].textContent;
 select.blur();
};
document.addEventListener('keydown',e=>{
 if(e.code==='Space'&&e.target!==$('diff')){e.preventDefault();if(!e.repeat)action()}
});
draw();connect();