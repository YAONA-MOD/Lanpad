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
const order = [8,9,10,21,11,13,12,15,25,16,14,17,26,4,0,1,2,3,5,6,7,18,19,20,22,23,24,27];
const creative = [21,22,23,24,25,15,3,11];
let inFolder = false, folderPage = 0;
function artwork(index){
  const art=document.createElement('i');
  art.className='art';
  art.style.setProperty('--x', index % 7 / 6 * 100 + '%');
  art.style.setProperty('--y', Math.floor(index/7) / 3 * 100 + '%');
  return art;
}
function folderView(open){
  if(open)folderPage=page;
  inFolder=open;
  page=open?0:folderPage;
  query.value='';
  $('.field').hidden=open;
  $('.back').hidden=!open;
  draw(open?1:-1);
  (open ? $('.back') : $('#folder'))?.focus({preventScroll:true});
}
$('.back').onclick=()=>folderView(false);
let page = 0, pages = 2, toastTimer;
const showHint = text => {
  clearTimeout(toastTimer);
  $('.hint').textContent = text;
  toastTimer = setTimeout(()=>$('.hint').textContent='',2200);
};
function draw(scroll = 0){
  const count = small.matches ? 12 : 14;
  const key = query.value.trim().replace(/\s/g,'').toLowerCase();
  const hits = inFolder ? creative : order.filter(i => items[i].join(' ').toLowerCase().replace(/\s/g,'').includes(key));
  pages = Math.ceil(hits.length/count);
  page = Math.min(page, Math.max(0,pages - 1));
  const results = hits.slice(page * count,(page + 1) * count);
  grid.replaceChildren();
  $('.hint').textContent='';
  pager.style.visibility=pages<=1?'hidden':'visible';
  // 预览中的文件夹使用同一套图标，打开时只切换网格内容。
  if(!key && !inFolder){
    if(!small.matches) results.splice(page?14:12,0,page?-2:-1);
    else if(page===pages-1) results.push(-1,-2);
  }
  results.forEach((index,pos) => {
    const tile = document.createElement('button');
    // 翻页沿手势方向分行回弹，图标和文件夹同时落位。
    if(!reduced.matches && scroll) tile.animate([
      {opacity:.15,transform:'translateX('+scroll*42+'px) scale(.95)'},
      {opacity:1,transform:'translateX(0) scale(1)'}
    ],{duration:370,delay:Math.floor(pos/(small.matches?4:5))*38,fill:'backwards',easing:'cubic-bezier(.2,1.25,.4,1)'});
    tile.className = 'tile';
    if(index<0){
      tile.className='shortcut';
      const art=document.createElement('i');
      const label=document.createElement('span');
      if(index===-1){
        tile.id='folder';
        art.className='art folder';
        creative.slice(0,4).forEach(i=>art.append(artwork(i)));
        label.textContent='创意工具';
        tile.onclick=()=>folderView(true);
      }else{
        art.className='art logo';
        label.textContent='岚启动台';
        tile.setAttribute('aria-label','观看岚启动台宣传片');
        tile.onclick=()=>openMedia(true);
      }
      tile.append(art,label);
      grid.append(tile);
      return;
    }
    tile.append(artwork(index),document.createElement('span'));
    const name = items[index][0];
    tile.lastChild.textContent = name;
    tile.addEventListener('click',()=>{
      if(!reduced.matches) tile.firstChild.animate([{transform:'scale(.96)'},{transform:'translateY(-9px) scale(1.065)'},{transform:'none'}],{duration:430,easing:'ease-out'});
      showHint('网页预览 · 安装后可启动本机的 ' + name);
    });
    grid.append(tile);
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
small.addEventListener('change',()=>{
  if(inFolder){inFolder=false;$('.back').hidden=true;$('.field').hidden=false;}
  page=0;draw();
});
let touch;
grid.addEventListener('touchstart',ev=>{touch=ev.touches[0]},{passive:true});
grid.addEventListener('touchend',ev=>{
  if(!touch)return;
  const end=ev.changedTouches[0], dx=touch.clientX-end.clientX, dy=touch.clientY-end.clientY;
  touch=null;
  if(Math.abs(dx)>Math.max(45,Math.abs(dy)) && pages>1){
    page=(page+pages+Math.sign(dx))%pages;
    draw(Math.sign(dx));
  }
},{passive:true});
stage.addEventListener('keydown',e=>{
  if(e.isComposing)return;
  if(e.key==='Enter' && e.target===query && query.value.trim())grid.querySelector('.tile')?.click();
  if(e.key==='Escape') {
    if(!palette.hidden){hidePalette();tune.focus();}
    else if(inFolder)folderView(false);
    else if(!query.value)query.blur();
  }
  if(e.target!==query && palette.hidden && pages>1 && ['ArrowRight','ArrowLeft'].includes(e.key)){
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
const colors=['#94445995','#1d417c87','#5033979c','#70839b88','#071932c7','#2670a57e'];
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
const player=$('.player'), quality=$('#quality'), chapter=$('#chapter'), filmError=$('.film-error');
const cuts=all('.chapters button');
const lightStream=small.matches || navigator.connection?.saveData || ['slow-2g','2g','3g'].includes(navigator.connection?.effectiveType);
quality.value=lightStream?'720':'1080';
cuts.forEach(btn=>{
  chapter.add(new Option(btn.querySelector('span:last-of-type').textContent,btn.dataset.start));
});
function selectCut(time){
  chapter.selectedIndex=cuts.filter(btn=>Number(btn.dataset.start)<=time).length;
}
function startFilm(time,play=true){
  const url='https://lanpad.yhclai.cn/media/lanpad-2027-'+quality.value+'.mp4';
  filmError.hidden=true;
  $('.film-error a').href=url;
  video.poster=$('.poster img').src;
  video.src=url;
  video.preload='auto';
  video.currentTime=time;
  selectCut(time);
  if(play)video.play().catch(()=>{ /* Native controls remain available if playback needs a tap. */ });
}
video.ontimeupdate=()=>selectCut(video.currentTime);
video.onerror=()=>{if(video.hasAttribute('src'))filmError.hidden=false};
chapter.onchange=()=>{
  video.currentTime=Number(chapter.value);
  video.play().catch(()=>{});
};
quality.onchange=()=>startFilm(video.currentTime,!video.paused || !!video.error);
function openMedia(movie,time=0){
  player.hidden=!movie; still.hidden=movie;
  if(!movie){still.src=$('#featureImage').src;still.alt=$('#featureImage').alt}
  dialog.showModal();
  if(movie)startFilm(time);
}
all('[data-start]').forEach(btn=>btn.onclick=e=>{
  e.preventDefault();
  openMedia(true,Number(btn.dataset.start));
});
$('.close').onclick=()=>dialog.close();
dialog.addEventListener('click',e=>{if(e.target===dialog)dialog.close()});
dialog.onclose=()=>{
  if(!video.hasAttribute('src'))return;
  video.pause();
  video.removeAttribute('src');
  video.preload='none';
  video.load();
};
$('.shot').onclick=()=>openMedia(false);
const picks=all('.picks button');
picks.forEach(btn=>btn.onclick=()=>{
  picks.forEach(b=>b.setAttribute('aria-pressed',String(b===btn)));
  const shot=$('#featureImage');
  shot.src='./assets/'+btn.dataset.image+'.webp?v=772';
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
    const offline=data.assets.find(x=>x.name==='Lanpad-Offline.exe'&&x.state==='uploaded'&&x.size);
    const asset=data.assets.find(x=>x.name==='Lanpad-Light.exe') || data.assets.find(x=>x.name==='Lanpad-Setup.exe') || data.assets.find(x=>x.name==='Lanpad-Setup-'+version+'.exe');
    if(!asset||asset.state!=='uploaded'||!asset.size)return;
    if(document.querySelector('.offline-link')&&!offline)return;
    if(offline){
      all('.offline-link').forEach(a=>a.href='https://github.com/YAONA-MOD/Lanpad/releases/download/'+data.tag_name+'/'+offline.name);
      all('[data-offline-size]').forEach(node=>node.textContent=(offline.size/1048576).toFixed(2)+' MiB');
    }
    all('[data-version]').forEach(node=>node.textContent='v'+version);
    all('[data-size]').forEach(node=>node.textContent=(asset.size/1048576).toFixed(2)+' MiB');
    all('.download').forEach(a=>a.href='https://github.com/YAONA-MOD/Lanpad/releases/download/'+data.tag_name+'/'+asset.name);
    if(local) $('.verify').innerHTML='<a href="https://github.com/YAONA-MOD/Lanpad/releases/tag/'+data.tag_name+'" target="_blank" rel="noopener">发布说明与 SHA-256 校验值 ↗</a>';
  }catch{ /* Retain the bundled version details and stable release URL when offline. */ }
}
releaseInfo();

// Progressive enhancement: all releases and figures remain readable without JS.
function selectHistory(group, onSelect) {
  const buttons = [...group.querySelectorAll('button')];
  function choose(index){
    buttons.forEach((b,i)=>b.setAttribute('aria-pressed',String(i===index)));
    onSelect(buttons[index],index);
  }
  buttons.forEach((b,i)=>b.onclick=()=>choose(i));
  choose(0);
  group.hidden=false;
  return choose;
}
const plots=all('.plot');
selectHistory($('.bench .switches'),(_,index)=>{
  plots.forEach((p,i)=>p.hidden=i!==index);
  if(!reduced.matches)plots[index].animate([{opacity:.35,transform:'translateY(5px)'},{opacity:1,transform:'none'}],{duration:250,easing:'ease-out'});
});
const entries=all('.entries details'),more=$('.more-versions');
function showEntries(major,expanded){
  entries.forEach((item,i)=>{
    item.hidden=major ? item.dataset.series!==major : !expanded && i>=4;
  });
  more.hidden=!!major || entries.length<=4;
  more.textContent=expanded?'收起早期版本':'查看全部 '+entries.length+' 个版本';
  more.setAttribute('aria-expanded',String(expanded));
}
const filterReleases=selectHistory($('.history .switches'),button=>showEntries(button.dataset.major,false));
more.onclick=()=>{
  const expanded=more.getAttribute('aria-expanded')==='true';
  showEntries('',!expanded);
  if(expanded)$('#updates').scrollIntoView();
};
function showAnchor(){
  const target=document.getElementById(location.hash.slice(1));
  if(entries.includes(target)){
    filterReleases(0);
    showEntries('',true);
    target.open=true;
    target.scrollIntoView();
  }else if(target===$('#counting') && !target.hidden){
    target.open=true;
    target.scrollIntoView();
  }
}
window.addEventListener('hashchange',showAnchor);
showAnchor();
$('.traffic').onclick=()=>$('#counting').open=true;
async function counts(){
  if(document.hidden)return;
  try{
    const res=await fetch('./stats.json',{cache:'no-store',credentials:'omit'});
    if(!res.ok)return;
    const {views,downloads,since,updated,trend}=await res.json();
    trend90(trend);
    if(![views,downloads].every(n=>Number.isSafeInteger(n)&&n>=0) ||
       !/^\d{4}-\d\d-\d\d$/.test(since)||!Number.isFinite(Date.parse(updated)))return;
    $('[data-views]').textContent=views.toLocaleString('zh-CN');
    $('[data-downloads]').textContent=downloads.toLocaleString('zh-CN');
    $('[data-since]').textContent=since;
    $('[data-updated]').textContent=updated.slice(0,16).replace('T',' ');
    if($('.traffic').hidden){
      $('.traffic').hidden=$('#counting').hidden=false;
      if(location.hash==='#counting')showAnchor();
    }
  }catch{ /* Never replace a missing counter with an invented number. */ }
}
if(document.body.dataset.localRelease){
  counts();
  setInterval(counts,60000);
}

function trend90(days){
  if(!Array.isArray(days)||!days.length||days.length>7||days.some(d=>!/^\d{4}-\d\d-\d\d$/.test(d.date)||
    ![d.views,d.downloads].every(n=>Number.isSafeInteger(n)&&n>=0)))return;
  const peak=Math.max(1,...days.map(d=>d.views));
  $('#daily-list').replaceChildren(...days.map(d=>{
    const row=document.createElement('div'),bar=document.createElement('i');
    bar.style.width=d.views*100/peak+'%';
    const text=(tag,v)=>{const el=document.createElement(tag);el.textContent=v;return el};
    row.append(text('time',d.date.slice(5).replace('-','/')),bar,text('b',d.views+' 浏览'),text('b',d.downloads+' 下载'));
    return row;
  }));
  $('.daily').hidden=false;
}
{
  const slides=[
    ['昨天修改的 PSD','加入中转站',[['Ps','山岚 · 主视觉.psd','21:06'],['Ps','桌面海报.psd','18:32'],['Ps','封面设计.psd','15:24']]],
    ['文件中转站','打包 ZIP',[['Ps','山岚 · 主视觉.psd','设计稿'],['PNG','透明标志.png','图片'],['PDF','交付说明.pdf','文档']]],
    ['智能工作区','恢复窗口',[['Ps','Photoshop','主屏 · 左侧'],['Ai','Illustrator','主屏 · 右侧'],['▤','项目资料','副屏']]]
  ];
  let scene=0;
  const shell=$('.demo-glass'),tabs=all('.studio-tabs button'),list=$('#demo-list'),next=$('#demo-next');
  function choose(i,first){
    scene=i;
    tabs.forEach((el,j)=>el.setAttribute('aria-pressed',j===i));
    const [label,action,files]=slides[i];
    $('#demo-query').textContent=label;
    next.textContent=action;
    const rows=files.map(([icon,name,info],j)=>{
      const b=document.createElement('button');
      b.className='demo-item';
      b.setAttribute('aria-pressed',scene===0?j===0:true);
      for(const [tag,text] of [['b',icon],['span',j===0&&first?first:name],['i',info]]){
        const el=document.createElement(tag);el.textContent=text;b.append(el);
      }
      b.onclick=()=>{
        if(scene===0)rows.forEach(row=>row.setAttribute('aria-pressed',row===b));
        else b.setAttribute('aria-pressed',b.getAttribute('aria-pressed')!=='true');
        update();
      };
      return b;
    });
    const total=()=>rows.filter(b=>b.getAttribute('aria-pressed')==='true').length;
    function update(){
      next.disabled=!total();
      next.textContent=action;
      $('#demo-msg').textContent=scene===0?'3 个结果 · 点击选择':'已选 '+total()+' 项';
    }
    list.replaceChildren(...rows);update();
    next.onclick=()=>{
      if(next.textContent==='再试一次')return choose(0);
      if(!scene)return choose(1,list.querySelector('[aria-pressed=true] span').textContent);
      $('#demo-msg').textContent=scene===1?total()+' 项已打包到 Lanpad.zip':'已恢复 '+total()+' 个窗口';
      next.textContent='再试一次';
    };
    if(!reduced.matches){
      shell.getAnimations().forEach(a=>a.cancel());
      shell.animate([{transform:'translateY(10px) scale(.968)'},{transform:'translateY(-2px) scale(1.007)',offset:.63},{transform:'none'}],{duration:410,easing:'cubic-bezier(.2,.74,.3,1)'});
      rows.forEach((row,j)=>row.animate([{opacity:.2,transform:'translateX(14px)'},{opacity:1,transform:'none'}],{delay:35*j,duration:310,fill:'backwards',easing:'cubic-bezier(.2,1.16,.34,1)'}));
    }
  }
  tabs.forEach((b,i)=>b.onclick=()=>choose(i));
  choose(0);
  shell.onpointermove=e=>{
    if(!reduced.matches)shell.style.setProperty('--light',100*(e.clientX-shell.getBoundingClientRect().left)/shell.offsetWidth+'%');
  };
  $('#sample90').onclick=()=>{
    const a=document.createElement('a');
    a.href=URL.createObjectURL(new Blob(['Lanpad/1\nshelf\n'],{type:'text/plain;charset=utf-8'}));
    a.download='交付文件.lanplugin';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1500);
  };
}
