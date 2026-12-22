#include "CgBI.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <zlib.h>

static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
static uint8_t paeth(uint8_t a, uint8_t b, uint8_t c) {
    int p=(int)a+b-c, pa=abs(p-a), pb=abs(p-b), pc=abs(p-c);
    return pa<=pb && pa<=pc ? a : (pb<=pc ? b : c);
}
int cgbi_decode(const uint8_t *in, size_t n, uint8_t **rgba, uint32_t *w, uint32_t *h) {
    static const uint8_t sig[8]={137,80,78,71,13,10,26,10};
    if (!in || n<8 || memcmp(in,sig,8)) return 0;
    size_t pos=8, idat_n=0, idat_cap=0; uint8_t *idat=NULL;
    int cgbi=0, got_ihdr=0, ended=0; uint32_t width=0,height=0;
    uint8_t depth=0,type=0;
    while (pos+12<=n) {
        uint32_t len=be32(in+pos); const uint8_t *tag=in+pos+4;
        if ((size_t)len > n-pos-12) goto fail;
        const uint8_t *data=in+pos+8;
        if (!memcmp(tag,"CgBI",4)) cgbi=1;
        else if (!memcmp(tag,"IHDR",4) && len==13) {
            width=be32(data); height=be32(data+4); depth=data[8]; type=data[9]; got_ihdr=1;
            if (!width || !height || depth!=8 || type!=6 || data[10] || data[11] || data[12]) goto fail;
        } else if (!memcmp(tag,"IDAT",4)) {
            if (len > SIZE_MAX-idat_n) goto fail;
            size_t need=idat_n+len;
            if (need>idat_cap) { size_t cap=need; uint8_t *p=realloc(idat,cap); if(!p) goto fail; idat=p; idat_cap=cap; }
            memcpy(idat+idat_n,data,len); idat_n=need;
        } else if (!memcmp(tag,"IEND",4)) { ended=1; break; }
        pos += (size_t)len+12;
    }
    if (!cgbi || !got_ihdr || !ended || width>UINT32_MAX/4 || height>SIZE_MAX/((size_t)width*4+1)) goto fail;
    size_t stride=(size_t)width*4, raw_n=(stride+1)*height, out_n=stride*height;
    if (!idat_n || idat_n>UINT_MAX || raw_n>UINT_MAX) goto fail;
    uint8_t *raw=malloc(raw_n), *out=malloc(out_n); if(!raw || !out) { free(raw); free(out); goto fail; }
    z_stream zs={0}; zs.next_in=idat; zs.avail_in=(uInt)idat_n; zs.next_out=raw; zs.avail_out=(uInt)raw_n;
    if (inflateInit2(&zs,-15)!=Z_OK) { free(raw); free(out); goto fail; }
    int zr=inflate(&zs,Z_FINISH); inflateEnd(&zs);
    if (zr!=Z_STREAM_END || zs.total_out!=raw_n) { free(raw); free(out); goto fail; }
    for (uint32_t y=0;y<height;y++) {
        uint8_t *row=raw+(size_t)y*(stride+1)+1, *prev=y ? raw+(size_t)(y-1)*(stride+1)+1 : NULL;
        uint8_t filter=raw[(size_t)y*(stride+1)]; if(filter>4) { free(raw); free(out); goto fail; }
        for(size_t x=0;x<stride;x++) {
            uint8_t a=x>=4?row[x-4]:0, b=prev?prev[x]:0, c=(prev&&x>=4)?prev[x-4]:0;
            if(filter==1) row[x]=(uint8_t)(row[x]+a);
            else if(filter==2) row[x]=(uint8_t)(row[x]+b);
            else if(filter==3) row[x]=(uint8_t)(row[x]+((a+b)>>1));
            else if(filter==4) row[x]=(uint8_t)(row[x]+paeth(a,b,c));
        }
        for(uint32_t x=0;x<width;x++) {
            uint8_t b=row[x*4], g=row[x*4+1], r=row[x*4+2], a=row[x*4+3]; size_t o=((size_t)y*width+x)*4;
            /* CgBI stores premultiplied BGRA; expose straight RGBA to caller. */
            out[o]=a ? (uint8_t)(((unsigned)r*255+a/2)/a>255?255:((unsigned)r*255+a/2)/a) : 0;
            out[o+1]=a ? (uint8_t)(((unsigned)g*255+a/2)/a>255?255:((unsigned)g*255+a/2)/a) : 0;
            out[o+2]=a ? (uint8_t)(((unsigned)b*255+a/2)/a>255?255:((unsigned)b*255+a/2)/a) : 0;
            out[o+3]=a;
        }
    }
    free(raw); free(idat); *rgba=out; *w=width; *h=height; return 1;
fail: free(idat); return 0;
}
void cgbi_free(void *p) { free(p); }
