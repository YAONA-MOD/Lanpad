// Optional asset rebuild: npm install --no-save --no-package-lock @resvg/resvg-js@2.6.2
// Run node tools/brand.cjs from the root. Normal Windows builds use the committed ICO.
const fs = require('node:fs');
const { Resvg } = require('@resvg/resvg-js');
const art = fs.readFileSync('docs/assets/lan.svg','utf8');
// Preserve the blue gaps at 100–150% taskbar scaling.
const small = art.replace(/<g transform="translate\(0 6\)"[\s\S]*?<\/g>/,'')
    .replace('r="16" fill="#fff"', 'r="18" fill="#fff"')
    .replace('<use href="#peak" fill=', '<use href="#peak" transform="translate(0 -6)" fill=')
    .replace('<use href="#tail" fill=', '<use href="#tail" transform="translate(0 8)" fill=')
    .replace(/<path d="M73 199[^>]+\/>/,'')
    .replace('stroke-width="4"', 'stroke-width="1"');
const sizes = [16,20,24,28,32,36,40,48,56,64,72,80,96,128,160,192,256];
const table = Buffer.alloc(6 + sizes.length * 16);
table.writeUInt16LE(1,2);
table.writeUInt16LE(sizes.length,4);
let offset = table.length;
const frames = sizes.map((n,index) => {
    const frame = new Resvg(n <= 24 ? small : art, {fitTo:{mode:'width',value:n}}).render();
    let payload;
    if(n <= 64){
        // Classic bottom-up, straight-alpha BGRA plus a DWORD-aligned AND mask.
        const stride = 4*Math.ceil(n/32);
        payload=Buffer.alloc(40+4*n*n+stride*n);
        payload.writeUInt32LE(40,0);
        payload.writeUInt32LE(n,4);
        payload.writeUInt32LE(n*2,8);
        payload.writeUInt16LE(1,12);
        payload.writeUInt16LE(32,14);
        payload.writeUInt32LE(4*n*n,20);
        const pixels=frame.pixels;
        for(let y=0;y<n;y++) for(let x=0;x<n;x++){
            const a=(y*n+x)*4, b=40+((n-y-1)*n+x)*4;
            const alpha=pixels[a+3];
            payload[b+3]=alpha;
            if(!alpha) payload[40+n*n*4+(n-y-1)*stride+(x>>3)]|=128>>(x%8);
            else for(let c=0;c<3;c++)
                payload[b+c]=Math.min(255, Math.round(255*pixels[a+2-c]/alpha));
        }
    }else payload=frame.asPng();
    const i=6+16*index;
    table[i]=table[i+1]=n%256;
    table.writeUInt16LE(1,i+4);
    table.writeUInt16LE(32,i+6);
    table.writeUInt32LE(payload.length,i+8);
    table.writeUInt32LE(offset,i+12);
    offset+=payload.length;
    return payload;
});
const ico=Buffer.concat([table,...frames]);
fs.writeFileSync('src/lan.ico',ico);
fs.writeFileSync('docs/assets/lan.ico',ico);
