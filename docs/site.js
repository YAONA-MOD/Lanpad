'use strict';
const $ = selector => document.querySelector(selector);
const all = selector => [...document.querySelectorAll(selector)];
const reduced = matchMedia('(prefers-reduced-motion: reduce)');
const small = matchMedia('(max-width: 760px)');
const grid = $('#grid'), pager = $('#pager'), query = $('#query'), stage = $('.stage');
const items = [
  ['天气','tianqi tq weather'],['时钟','clock shizhong sz'],['计算器','calc jisuanqi jsq'],['画图','paint huatu ht'],
  ['设置','settings shezhi sz'],['终端','terminal zhongduan zd'],['录音机','luyinji lyj recorder'],['相机','camera xiangji xj'],
  ['Chrome','google 谷歌 浏览器 guge'],['微信','wechat weixin wx'],['VS Code','vscode visual studio code 编辑器'],['照片','zhaopian zp photos 图片'],
  ['QQ 音乐','qqyinyue qq音乐 qqmusic'],['ChatGPT','openai gpt'],['Edge','microsoft 浏览器'],['剪映','jianying jy capcut'],
  ['Steam','游戏'],['WPS Office','文档 金山'],['百度网盘','baiduwangpan bdwp'],['QQ','腾讯'],
  ['应用商店','yingyongshangdian yysd store'],['Photoshop','adobe ps'],['Illustrator','adobe ai'],['Premiere Pro','adobe pr'],
  ['After Effects','adobe ae'],['Blender','bl 3d'],['Claude','ai'],['钉钉','dingding dd']
];
const order = [8,9,10,21,12,13,11,14,15,16,25,26,17,4,0,1,2,3,5,6,7,18,19,20,22,23,24,27];
let page = 0, pages = 2, toastTimer;
const showHint = text => {
  clearTimeout(toastTimer);
  $('.hint').textContent = text;
  toastTimer = setTimeout(()=>$('.hint').textContent='',2200);
};
function draw(scroll = 0){
  const count = small.matches ? 12 : 14;
  const key = query.value.trim().replace(/\s/g,'').toLowerCase();
  const hits = order.filter(i => items[i].join(' ').toLowerCase().replace(/\s/g,'').includes(key));
  pages = Math.ceil(hits.length/count);
  page = Math.min(page, Math.max(0,pages - 1));
  const results = hits.slice(page * count,(page + 1) * count);
  grid.replaceChildren();
  results.forEach((index,pos) => {
    const tile = document.createElement('button');
    tile.className = 'tile';
    tile.innerHTML = '<i class="art"></i><span></span>';
    const name = items[index][0];
    tile.lastChild.textContent = name;
    tile.style.setProperty('--x', index % 7 / 6 * 100 + '%');
    tile.style.setProperty('--y', Math.floor(index/7) / 3 * 100 + '%');
    tile.addEventListener('click',()=>{
      if(!reduced.matches) tile.firstChild.animate([{transform:'scale(.91)'},{transform:'translateY(-9px) scale(1.08)'},{transform:'none'}],{duration:430,easing:'ease-out'});
      showHint('网页预览 · 安装后可启动本机的 ' + name);
    });
    grid.append(tile);
    if(!reduced.matches && scroll) tile.animate([
      {opacity:.15,transform:'translateX('+scroll*42+'px) scale(.93)'},
      {opacity:1,transform:'translateX(0) scale(1)'}
    ],{duration:370,delay:Math.floor(pos/(small.matches?4:7))*38,fill:'backwards',easing:'cubic-bezier(.2,1.25,.4,1)'});
  });
  if(!results.length) grid.innerHTML='<p class="empty">示例里没有这个应用<br>试试「微信」或「PS」</p>';
  pager.replaceChildren();
  for(let i=0; i<pages; i++){
    const dot = document.createElement('button');
    dot.setAttribute('aria-label','第 '+(i+1)+' 页');
    dot.setAttribute('aria-current',i===page);
    dot.onclick=()=>{const diff=i-page;page=i;draw(Math.sign(diff));pager.children[i].focus({preventScroll:true});};
    pager.append(dot);
  }
}
query.addEventListener('input',()=>{page=0;draw()});
small.addEventListener('change',()=>{page=0;draw()});
let touch;
grid.addEventListener('touchstart',ev=>{touch=ev.touches[0].clientX},{passive:true});
grid.addEventListener('touchend',ev=>{
  const dx=touch-ev.changedTouches[0].clientX;
  if(Math.abs(dx)>45 && pages>1){
    page=(page+pages+Math.sign(dx))%pages;
    draw(Math.sign(dx));
  }
},{passive:true});
stage.addEventListener('keydown',e=>{
  if(e.key==='Escape') {hidePalette();query.blur()}
  if(e.target!==query && pages>1 && ['ArrowRight','ArrowLeft'].includes(e.key)){
    const d=e.key==='ArrowLeft'?-1:1;
    page=(page+pages+d)%pages; draw(d); pager.children[page].focus();
  }
});
draw();
const palette=$('#palette'), tune=$('.tune');
function hidePalette(){palette.hidden=true;tune.setAttribute('aria-expanded','false')}
tune.onclick=()=>{
  palette.hidden=!palette.hidden;
  tune.setAttribute('aria-expanded',String(!palette.hidden));
};
const themes=['晨曦','深海','极光','月白','曜石','水晶'];
const colors=['#af5e6c58','#20427b49','#6547b475','#93aabe65','#061634a8','#487db733'];
themes.forEach((theme,i)=>{
  const b=document.createElement('button');
  b.innerHTML='<i></i>'+theme;
  b.style.setProperty('--sample', colors[i].slice(0,7));
  b.setAttribute('aria-pressed',String(i===1));
  b.onclick=()=>{
    all('#palette button').forEach(x=>x.setAttribute('aria-pressed',String(x===b)));
    stage.style.setProperty('--tone',colors[i]); hidePalette();tune.focus({preventScroll:true});
  };
  $('#palette div').append(b);
});
const nav=$('#nav'), menu=$('#menu');
function navigation(open){nav.classList.toggle('open',open);menu.setAttribute('aria-expanded',String(open))}
menu.onclick=()=>navigation(!nav.classList.contains('open'));
document.addEventListener('click',e=>{
  if(!tune.contains(e.target)&&!palette.contains(e.target))hidePalette();
  if(!menu.contains(e.target))navigation(false);
});
document.addEventListener('keydown',e=>{if(e.key==='Escape'){navigation(false);hidePalette()}});
const dialog=$('dialog'), video=$('video'), still=$('dialog img');
function openMedia(movie){
  video.hidden=!movie; still.hidden=movie;
  if(!movie){still.src=$('#featureImage').src;still.alt=$('#featureImage').alt}
  dialog.showModal();
  if(movie)video.play().catch(()=>{});
}
$('.watch').onclick=()=>openMedia(true);
$('.close').onclick=()=>dialog.close();
dialog.addEventListener('click',e=>{if(e.target===dialog)dialog.close()});
dialog.onclose=()=>{video.pause();if(video.readyState)video.currentTime=0};
$('.shot').onclick=()=>openMedia(false);
const picks=all('.picks button');
picks.forEach(btn=>btn.onclick=()=>{
  picks.forEach(b=>b.setAttribute('aria-pressed',String(b===btn)));
  const shot=$('#featureImage');
  shot.src='./assets/'+btn.dataset.image+'.webp?v=431';
  shot.alt=btn.querySelector('strong').textContent;
  if(!reduced.matches)shot.animate([{opacity:.55,transform:'scale(1.025)'},{opacity:1,transform:'none'}],{duration:310,easing:'ease-out'});
});
// On a self-hosted build the local installer works even if GitHub cannot be reached.
async function releaseInfo(){
  try {
    const res=await fetch('https://api.github.com/repos/YAONA-MOD/Lanpad/releases/latest',{signal:AbortSignal.timeout(5500),credentials:'omit'});
    if(!res.ok)return;
    const data=await res.json();
    if(data.draft||data.prerelease||!/^v?\d+\.\d+\.\d+$/.test(data.tag_name))return;
    const version=data.tag_name.replace(/^v/,'');
    const local=document.body.dataset.localRelease;
    if(local){
      const a=version.split('.').map(Number), b=local.split('.').map(Number);
      const difference=a.findIndex((part,i)=>part!==b[i]);
      if(difference===-1||a[difference]<b[difference])return;
    }
    const asset=data.assets.find(x=>x.name==='Lanpad-Setup.exe') || data.assets.find(x=>x.name==='Lanpad-Setup-'+version+'.exe');
    if(!asset||asset.state!=='uploaded'||!asset.size)return;
    all('[data-version]').forEach(node=>node.textContent='v'+version);
    all('[data-size]').forEach(node=>node.textContent=(asset.size/1048576).toFixed(2)+' MiB');
    all('.download').forEach(a=>a.href='https://github.com/YAONA-MOD/Lanpad/releases/download/'+data.tag_name+'/'+asset.name);
    if(local) $('.verify').innerHTML='<a href="https://github.com/YAONA-MOD/Lanpad/releases/tag/'+data.tag_name+'" target="_blank" rel="noopener">发布说明与 SHA-256 校验值 ↗</a>';
  }catch{ /* Retain the bundled version details and stable release URL when offline. */ }
}
releaseInfo();
