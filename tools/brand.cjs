// Optional asset rebuild: npm install --no-save --no-package-lock sharp@0.35.6
// Run node tools/brand.cjs from the root. Normal Windows builds use the committed ICO.
const fs = require('node:fs');
const sharp = require('sharp');
const sizes = [16,20,24,28,32,36,40,48,56,64,72,80,96,128,160,192,256];

async function frame(n) {
    // The compact mark keeps the opening in the peak clear at tray sizes.
    const source = n <= 24 ? 'docs/assets/lan.svg' : 'tools/lan.png';
    const img = sharp(source).resize(n, n).ensureAlpha();
    if (n > 64) return img.png({compressionLevel:9}).toBuffer();

    // ICO DIBs use bottom-up, straight-alpha BGRA and a DWORD-aligned AND mask.
    const pixels = await img.raw().toBuffer();
    const stride = 4 * Math.ceil(n / 32);
    const payload = Buffer.alloc(40 + 4*n*n + stride*n);
    payload.writeUInt32LE(40,0);
    payload.writeUInt32LE(n,4);
    payload.writeUInt32LE(n*2,8);
    payload.writeUInt16LE(1,12);
    payload.writeUInt16LE(32,14);
    payload.writeUInt32LE(4*n*n,20);
    for (let y=0; y<n; y++) for (let x=0; x<n; x++) {
        const a=(y*n+x)*4, b=40+((n-y-1)*n+x)*4;
        payload[b+3]=pixels[a+3];
        if (!pixels[a+3]) payload[40+n*n*4+(n-y-1)*stride+(x>>3)] |= 128>>(x%8);
        else for (let c=0; c<3; c++) payload[b+c]=pixels[a+2-c];
    }
    return payload;
}

async function build() {
    const table = Buffer.alloc(6 + sizes.length*16);
    table.writeUInt16LE(1,2);
    table.writeUInt16LE(sizes.length,4);
    const frames = [];
    let offset = table.length;
    for (const [index,n] of sizes.entries()) {
        const payload = await frame(n);
        const i = 6+16*index;
        table[i]=table[i+1]=n%256;
        table.writeUInt16LE(1,i+4);
        table.writeUInt16LE(32,i+6);
        table.writeUInt32LE(payload.length,i+8);
        table.writeUInt32LE(offset,i+12);
        offset+=payload.length;
        frames.push(payload);
    }
    const ico = Buffer.concat([table,...frames]);
    fs.writeFileSync('src/lan.ico',ico);
    fs.writeFileSync('docs/assets/lan.ico',ico);
    fs.writeFileSync('docs/assets/lan.png',frames.at(-1));
}
build().catch(error => { console.error(error); process.exitCode = 1; });
