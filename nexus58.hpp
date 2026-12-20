#pragma once
#include <algorithm>
#include <type_traits>
#include <cassert>
#include <cstdint>
#ifdef __BMI2__
#include <immintrin.h>
#endif
namespace nexus58 {
using U=std::uint32_t;
template<bool Fast, U Version> struct T{unsigned char a[64512+(Version>=50 ? 3 : 0)]{};
    // Three guard bytes permit unaligned 32-bit access at the arena end.
    // They never extend the usable capacity.
    U word(U p) const {
        U bits;
        __builtin_memcpy(&bits,a+p/8,4);
        return bits;
    }
    void store(U p,U bits){ __builtin_memcpy(a+p/8,&bits,4); }
    void increment(U p){
        // Every count and cursor is bounded by its region population.
        // Therefore incrementing never carries into the next field.
        store(p,word(p)+(1u<<(p%8)));
    }
U R,L,H,lo,hi,sel,off,data; U get(U p,U w){
    if constexpr(Version>=50) return (word(p)>>(p%8)) & ((1u<<w)-1);
U sh=p%8,m=(sh+w+7)/8;uint64_t v=0;for(U i=0;i<m;i++)v|=uint64_t(a[p/8+i])<<(8*i);return (v>>sh)&((1u<<w)-1);}void set(U p,U w,U x){
    if constexpr(Version>=50){
        U mask=((1u<<w)-1)<<(p%8);
        store(p,(word(p)&~mask)|((x<<(p%8))&mask));
        return;
    }
U sh=p%8,m=(sh+w+7)/8;uint64_t v=0;for(U i=0;i<m;i++)v|=uint64_t(a[p/8+i])<<(8*i);uint64_t mask=uint64_t((1u<<w)-1)<<sh;v=(v&~mask)|(uint64_t(x)<<sh);for(U i=0;i<m;i++)a[p/8+i]=v>>(8*i);} U width(U g){return get(5*g,5);} U base(U g){
#ifdef __BMI2__
    if constexpr(Version>=49){
        // The sampled one is rank zero. Bits beyond the bitmap cannot
        // precede the requested one. Loads remain inside the byte arena.
        uint16_t anchor;
        __builtin_memcpy(&anchor,a+sel+2*(g/32),2);
        U byte=anchor/8, rank=g%32;
        uint64_t bits;
        __builtin_memcpy(&bits,a+hi+byte,8);
        bits &= ~0ULL << (anchor%8);
        uint64_t selected;
        while(!(selected=_pdep_u64(1ULL<<rank,bits))){
            rank-=__builtin_popcountll(bits);
            byte+=8;
            __builtin_memcpy(&bits,a+hi+byte,8);
        }
        U index=byte*8+__builtin_ctzll(selected);
        U low, shift=g*L;
        __builtin_memcpy(&low,a+lo+shift/8,4);
        return ((index-g)<<L) | ((low>>(shift%8)) & ((1u<<L)-1));
    }
#endif
U p=get(sel*8+(g/32)*16,16),left=g%32;while(left){++p;U b=a[hi+p/8] & (255u<<(p%8));if(!b){p|=7;continue;}U c=__builtin_popcount(b);if(c<left){left-=c;p|=7;continue;}while(--left)b&=b-1;p=(p&~7u)+__builtin_ctz(b);break;}return ((p-g)<<L)|get(lo*8+g*L,L);} U pos(U k){U g=k/16,s=get(off*8+(g/32)*16,16);if constexpr(Version>=50){
    if(s&32768) return data*8 + 16*(s&32767) + (k%512)*width(g);
}
if constexpr(Version>=49){
    // The directory already gives the exact offset at block boundaries.
    if((g&31)==0) return data*8+16*s+(k%16)*width(g);
    // Mask each group of eight 5-bit widths to the requested prefix.
    // Pair sums fit in 6 bits, four pairs per 10-bit lane across chunks.
    uint64_t total=0;
    for(U chunk=0;chunk<4;chunk++){
        uint64_t v;
        __builtin_memcpy(&v,a+(g/32)*20+5*chunk,8);
        U count=std::min(8u,(g%32)-std::min(g%32,8*chunk));
        v &= (1ULL<<(5*count))-1;
        total+=(v&0x7c1f07c1fULL)+((v>>5)&0x7c1f07c1fULL);
    }
    s+=(total&1023)+((total>>10)&1023)+((total>>20)&1023)+(total>>30);
}else if constexpr(Fast){U j=g/32*32; for(;j+8<=g;j+=8){uint64_t v=0; __builtin_memcpy(&v,a+5*j/8,5); v=(v&0x7c1f07c1fULL)+((v>>5)&0x7c1f07c1fULL); s+=(v&1023)+((v>>10)&1023)+((v>>20)&1023)+((v>>30)&1023);} for(;j<g;j++)s+=width(j);}else{for(U j=g/32*32;j<g;j++)s+=width(j);}return data*8+16*s+(k%16)*width(g);} U raw(U k){return get(pos(k),width(k/16));}void rawset(U k,U x){set(pos(k),width(k/16),x);}U cursor(U k){return base(k/16)+raw(k);}void advance(U k,U j){rawset(k,j-base(k/16)+1);}};
template<bool Fast, bool Reuse=false, U C=0, bool Fold=false, U Version=48> __attribute__((noinline)) long engine(U*a,U n,U K){if(!K||K>65536||n>16777215)return -1;T<Fast,Version> t;t.R=(K+15)/16;t.L=n>1048575?13:9;t.H=t.R+(n>>t.L);t.lo=(5*t.R+7)/8;t.hi=t.lo+(t.R*t.L+7)/8;t.sel=t.hi+(t.H+7)/8;t.off=t.sel+2*((t.R+31)/32);t.data=t.off+2*((t.R+31)/32);U tail=64512-4*t.R;if(t.data>tail)return -1;for(U i=0;i<n;i++){if(a[i]>=K)return -1;U p=(tail+4*(a[i]/16))*8;U c;__builtin_memcpy(&c,t.a+p/8,4);++c;__builtin_memcpy(t.a+p/8,&c,4);}U sum=0,s=0;for(U g=0;g<t.R;g++){U c;__builtin_memcpy(&c,t.a+tail+4*g,4);U w=c?32-__builtin_clz(c):0;t.set(5*g,5,w);U p=(sum>>t.L)+g;t.a[t.hi+p/8]|=1u<<(p%8);t.set(t.lo*8+g*t.L,t.L,sum&((1u<<t.L)-1));if(g%32==0)t.set(t.sel*8+(g/32)*16,16,p);if(g%32==0)t.set(t.off*8+(g/32)*16,16,s);sum+=c;s+=w;}if(t.data+2*s>64512)return -1;
if constexpr(Version>=50){
    // Accepted prefix offsets are below 32257, leaving bit 15 free.
    for(U g=0;g<t.R;g+=32){
        U j=g+1;
        const U end=std::min(t.R,g+32), width=t.width(g);
        while(j<end && t.width(j)==width) ++j;
        if(j==end)t.a[t.off+2*(g/32)+1]|=128;
    }
}
auto finish=[&](auto mode) __attribute__((always_inline)) -> long {
    constexpr bool fixed=decltype(mode)::value==1;
    constexpr bool sparse=decltype(mode)::value==2;
    constexpr bool mixed=decltype(mode)::value==3 || decltype(mode)::value==5;
    constexpr bool compact=decltype(mode)::value==4;
    constexpr bool direct=decltype(mode)::value==8;
    constexpr bool indexed=decltype(mode)::value==6;
    constexpr bool contiguous=decltype(mode)::value==7;
    constexpr bool predicted=decltype(mode)::value==9;
    constexpr bool cached=C && !predicted && !sparse && !mixed && !compact && !indexed && !contiguous && !direct;
    const U tags=(20*t.R+7)/8;
    auto position=[&](U k) __attribute__((always_inline)) {
        if constexpr(sparse)return 8*(t.data+64*t.get(16*(k/16),16)+4*(k%16));
        else if constexpr(contiguous){
            U relative=k-t.lo;
            return relative<t.hi ? 8*(t.data+16*t.R)+20*relative : 8*(t.data+k);
        }
        else if constexpr(direct){
            U field=t.word(32*(k/16));
            return t.data*8+8*k+16*(field>>21)+((field>>20)&1)*t.H*(k%16);
        }
        else if constexpr(predicted){
            U code=t.get(24*(k/16),12);
            return 8*t.data+8*k+2*(16*(code>>1)+(code&1)*(k%16));
        }
        else if constexpr(indexed){
            // The high nibble stores a local wide count and a width flag.
            U group=k/128, code=(t.word(24*(k/16))>>20)&15;
            U before=t.get(24*t.R+16*group,16);
            return 8*t.data+8*k+16*before+t.H*(16*(code>>1)+(code&1)*(k%16));
        }
        else if constexpr(compact){
            // Each 32-region group stores a bitmap and the number of
            // preceding wide regions. Only wide regions consume extra bits.
            U g=k/16, b=tags+6*(g/32), bit=g%32;
            U mask=t.word(8*b);
            U rank=t.get(8*(b+4),16)+__builtin_popcount(mask&((1u<<bit)-1));
            U wide=(mask>>bit)&1;
            return t.data*8+8*k+t.H*(16*rank+wide*(k%16));
        }
        else if constexpr(mixed){
            U id=t.a[tags+k/16];
            if constexpr(decltype(mode)::value==5){
                U wide=8*(t.data+16*t.R+40*(id-1))+20*(k%16);
                U narrow=8*(t.data+k);
                return narrow^((wide^narrow)&(0u-(id!=0)));
            }
            return id ? 8*(t.data+16*t.R+40*(id-1))+20*(k%16) : 8*(t.data+k);
        }
        else if constexpr(fixed)return t.data*8+9*k;
        else return t.pos(k);
    };
    auto fieldWidth=[&](U g){
        if constexpr(sparse)return 32u;
        else if constexpr(contiguous)return (16*g-t.lo)<t.hi ? 20u:8u;
        else if constexpr(direct)return 8u+t.H*((t.word(32*g)>>20)&1);
        else if constexpr(predicted)return 8u+2*(t.a[3*g]&1);
        else if constexpr(indexed)return 8u+t.H*((t.word(24*g)>>20)&1);
        else if constexpr(compact)return 8u+t.H*((t.word(8*(tags+6*(g/32)))>>(g%32))&1);
        else if constexpr(mixed)return 8u+12u*(t.a[tags+g]!=0);
        else if constexpr(fixed)return 9u;
        else return t.width(g);
    };
    auto regionBase=[&](U g){
        if constexpr(sparse)return 0u;
        else if constexpr(direct)return t.word(32*g)&1048575;
        else if constexpr(predicted){
            U record=t.word(24*g);
            return g*t.lo+((record>>1)&2047)*t.hi+((record>>12)&4095)-2048;
        }
        else if constexpr(indexed)return t.get(24*g,20);
        else if constexpr(contiguous || compact || mixed || (fixed && Version>=53))return t.get(20*g,20);
        else return t.base(g);
    };
auto readField=[&](U p,U z){
        if constexpr(sparse)return t.word(p);
        else return t.get(p,z);
    };
bool expanded=false;
if constexpr(fixed || direct || indexed || compact || predicted){
    // Stage byte counts in the front of the zeroed payload. Each packed
    // cursor starts at or beyond its byte slot, permitting reverse expansion.
    auto *counts=t.a+t.data;
    U overflowKey=K, high=0;
    // Skip byte staging for direct layouts with 13 to 16 bit counters.
    U i=0;
    if(!direct || t.H<=4 || t.H>=9)for(;i<n;i++){
        U x=a[i];
        if(__builtin_expect(++counts[x]==0,0)){
            if(high && overflowKey!=x)break;
            overflowKey=x;
            high+=256;
        }
    }
    if(i==n){
        U end=n;
        for(U g=t.R;g-->0;){
            U base=regionBase(g),left=end-base;
            for(U k=std::min(K,16*g+16);k-->16*g;){
                left-=counts[k]+(k==overflowKey?high:0);
                t.set(position(k),fieldWidth(g),left);
            }
            assert(!left);
            end=base;
        }
        expanded=true;
    }else __builtin_memset(counts,0,K);
}
if(!expanded){
for(U i=tail;i<64512;i++)t.a[i]=0;for(U i=0;i<n;i++){
    if constexpr(Version>=50)t.increment(position(a[i]));
    else t.rawset(a[i],t.raw(a[i])+1);
}
U prefix=0;
if constexpr(sparse){
    // Active regions are numbered in key order, so these are absolute cursors.
    for(U k=0;k<16*t.H;k++){
        U p=t.data*8+32*k, count=t.word(p);
        t.store(p,prefix);
        prefix+=count;
    }
}else for(U k=0;k<K;k++){if(k%16==0)prefix=0;if(!fieldWidth(k/16))continue;U p=position(k), z=fieldWidth(k/16);U c=t.get(p,z);t.set(p,z,prefix);prefix+=c;}
}
struct Descriptor { U tag,base,start,width; };
static_assert((C & (C-1)) == 0);
Descriptor cache[cached ? C : 1]{};
long w=0;
U start=0, remaining=n;
if constexpr(!cached && Version>50){
    // Take the B values into a queue. Their original slots become
    // holes. Each reserved cursor position is unique, even for equal keys.
    constexpr U B=Version==51?16:64;
    if(n>=4096){
        struct Pending {U x,j;};
        Pending queue[B];
        auto reserve=[&](U x) __attribute__((always_inline)) {
            U p=position(x);
            U base=regionBase(x/16);
            U bits=t.word(p);
            U shift=p%8;
            U z=sparse?0:fieldWidth(x/16);
            U j=sparse?bits:base+((bits>>shift)&((1u<<z)-1));
            assert(j<n);
            t.store(p,bits+(1u<<shift));
            __builtin_prefetch(a+j,1,1);
            return Pending{x,j};
        };
        // V52 distributes holes across the sorted destination space.
        const U stride=Version>=52 ? 1u<<(31-__builtin_clz(n/B)) : 1u;
        for(U i=0;i<B;i++)queue[i]=reserve(a[(i+1)*stride-1]);
        U live=B, tail=B;
        // Replace each processed entry in place. On reaching a hole,
        // move the final live entry into the gap for the next sweep.
        while(live){
            U i=0;
            // Fetch independent destinations together before updating cursors.
            for(;i+4<=live;i+=4){
                U y[4];
                bool hole=false;
                #pragma GCC unroll 4
                for(U r=0;r<4;r++){
                    U j=queue[i+r].j;
                    y[r]=a[j];
                    hole|=(j<B*stride && !((j+1)&(stride-1)));
                }
                if(__builtin_expect(hole,0))break;
                #pragma GCC unroll 4
                for(U r=0;r<4;r++){
                    auto item=queue[i+r];
                    if(y[r]!=item.x){a[item.j]=item.x; ++w;}
                    queue[i+r]=reserve(y[r]);
                }
                tail+=4;
            }
            #pragma GCC unroll 4
            for(;i<live;i++){
                auto item=queue[i];
                U y=a[item.j];
                if(y!=item.x){a[item.j]=item.x; ++w;}
                if(__builtin_expect(item.j>=B*stride || ((item.j+1)&(stride-1)),1)){
                    queue[i]=reserve(y);
                    ++tail;
                }else queue[i]=queue[--live];
            }
        }
        start=Version>=52?0:B;
        if(tail==n)return w;
        remaining=n-tail;
    }
}
for(U i=start;i<n;i++){U x=a[i],p=0,b=0,z=0; auto locate=[&]() __attribute__((always_inline)) {
if constexpr(cached){
    static_assert(Reuse);
    U g=x/16;
    auto &d=cache[(Fold ? (g ^ (g>>5) ^ (g>>10)) : g) & (C-1)];
    // Region metadata stays immutable while the packed cursor changes.
    if(d.tag!=g+1) d={g+1,t.base(g),t.pos(g*16),t.width(g)};
    b=d.base;
    z=d.width;
    p=d.start+(x%16)*z;
    return b+readField(p,z);
}else if constexpr(Reuse){p=position(x);b=regionBase(x/16);z=fieldWidth(x/16);return b+readField(p,z);}else return t.cursor(x);};auto advance=[&](U j){if constexpr(Version>=50)t.increment(p);else if constexpr(Reuse)t.set(p,z,j-b+1);else t.advance(x,j);};U j=locate();if(j>i){
    // The same key shares one cursor. Skip only equal values below it.
    if constexpr(Version>=52 && !cached)while(i+1<j && a[i+1]==x)++i;
    continue;
}while(j!=i){assert(j<n);U y=a[j];if(y!=x){a[j]=x;++w;}advance(j);--remaining;x=y;j=locate();}if(a[i]!=x){a[i]=x;++w;}advance(i);if(!--remaining)return w;}return w;
};
if constexpr(Version>=54){
    if(n>=4096){
        U active=0,heavy=0,peak=0;
        for(U g=0;g<t.R;g++){
            U count=t.word((tail+4*g)*8);
            active+=count!=0;
            heavy+=count>255; peak=std::max(peak,count);
        }
        U directory=(2*t.R+3)&~3u;
        if(directory+64*active<=64512){
            U id=0;
            for(U g=0;g<t.R;g++)
                if(t.word((tail+4*g)*8))t.set(16*g,16,id++);
            t.H=active;
            t.data=directory;
            __builtin_memset(t.a+directory,0,64*active);
            return finish(std::integral_constant<int,2>{});
        }
        if constexpr(Version>=54){
            U tags=(20*t.R+7)/8;
            // Reserve a narrow slot for every key. Wide regions use a side table.
            if(n<(1u<<20) && !(heavy==1 && peak>n/4 && 20*t.R+24<=64512) && heavy<=255 && tags+17*t.R+40*heavy<=64512){
                U base=0,id=0;
                for(U g=0;g<t.R;g++){
                    U count=t.word((tail+4*g)*8);
                    t.set(20*g,20,base);
                    t.a[tags+g]=count>255 ? ++id : 0;
                    base+=count;
                }
                t.data=tags+t.R;
                __builtin_memset(t.a+t.data,0,16*t.R+40*heavy);
                if constexpr(Version>=55){
                    // Check neighboring inputs at 256 positions. Frequent
                    // switches between widths favor arithmetic selection.
                    U flips=0;
                    for(U i=0;i<256;i++){
                        U j=i*(n/256);
                        flips+=bool(t.a[tags+a[j]/16])!=bool(t.a[tags+a[j+1]/16]);
                    }
                    if constexpr(Version>=56){
                        if(heavy && flips<64){
                            U first=0;
                            while(!t.a[tags+first])++first;
                            if(first+heavy<=t.R && t.a[tags+first+heavy-1]==heavy){
                                t.lo=16*first;
                                t.hi=16*heavy;
                                return finish(std::integral_constant<int,7>{});
                            }
                        }
                    }
                    if(flips>=64)return finish(std::integral_constant<int,5>{});
                }
                return finish(std::integral_constant<int,3>{});
            }
            if constexpr(Version>=55){
                U data=tags+6*((t.R+31)/32);
                if(n<(1u<<20) && peak>=512 && heavy){
                    U extra=24-__builtin_clz(peak);
                    U bytes=16*t.R+2*extra*heavy;
                    if constexpr(Version>=56){
                        if(4*t.R+bytes<=64512 && extra*heavy<2048){
                            U base=0,offset=0;
                            for(U r=0;r<t.R;r++){
                                U count=t.word((tail+4*r)*8);
                                U wide=count>255;
                                t.store(32*r,base|(wide<<20)|(offset<<21));
                                offset+=extra*wide;
                                base+=count;
                            }
                            t.H=extra;
                            t.data=4*t.R;
                            __builtin_memset(t.a+t.data,0,bytes);
                            return finish(std::integral_constant<int,8>{});
                        }
                        U indexBytes=3*t.R+2*((t.R+7)/8);
                        if(indexBytes+bytes<=64512){
                            U base=0,rank=0;
                            for(U g=0;g<t.R;g+=8){
                                t.set(24*t.R+16*(g/8),16,rank*extra);
                                U local=0;
                                for(U r=g;r<std::min(t.R,g+8);r++){
                                    U count=t.word((tail+4*r)*8);
                                    U wide=count>255;
                                    t.set(24*r,24,base|(wide<<20)|(local<<21));
                                    base+=count;
                                    local+=wide;
                                }
                                rank+=local;
                            }
                            t.H=extra;
                            t.data=indexBytes;
                            __builtin_memset(t.a+indexBytes,0,bytes);
                            return finish(std::integral_constant<int,6>{});
                        }
                    }
                    // Predict the cumulative population from the two class means.
                    // Validate every residual before overwriting fallback metadata.
                    if(extra==2 && heavy<=2047 && heavy<t.R && 3*t.R+bytes<=64512){
                        U hot=0;
                        for(U g=0;g<t.R;g++){
                            U c=t.word(8*(tail+4*g));
                            if(c>255)hot+=c;
                        }
                        U cold=t.R-heavy;
                        U mean=(n-hot+cold/2)/cold;
                        U excess=(hot+heavy/2)/heavy-mean;
                        U base=0,rank=0,g=0;
                        for(;g<t.R;g++){
                            U c=t.word(8*(tail+4*g));
                            if(base+2048-g*mean-rank*excess>=4096)break;
                            base+=c;
                            rank+=c>255;
                        }
                        if(g==t.R){
                            base=rank=0;
                            for(g=0;g<t.R;g++){
                                U c=t.word(8*(tail+4*g));
                                U delta=base+2048-g*mean-rank*excess;
                                t.set(24*g,24,(delta<<12)|(rank<<1)|(c>255));
                                base+=c;
                                rank+=c>255;
                            }
                            t.lo=mean; t.hi=excess; t.H=extra; t.data=3*t.R;
                            __builtin_memset(t.a+t.data,0,bytes);
                            return finish(std::integral_constant<int,9>{});
                        }
                    }
                    if(data+bytes<=64512){
                        U base=0,rank=0;
                        for(U g=0;g<t.R;g+=32){
                            U mask=0,loc=tags+6*(g/32);
                            t.set(8*(loc+4),16,rank);
                            for(U r=g;r<std::min(t.R,g+32);r++){
                                U count=t.word((tail+4*r)*8);
                                t.set(20*r,20,base);
                                base+=count;
                                if(count>255){mask|=1u<<(r-g);++rank;}
                            }
                            t.store(8*loc,mask);
                        }
                        t.H=extra;
                        t.data=data;
                        __builtin_memset(t.a+data,0,bytes);
                        return finish(std::integral_constant<int,4>{});
                    }
                }
            }
        }
    }
}
if constexpr(!C && Version>=53){
    // The population test covers even the final cursor after all advances.
    // Keep the original capacity test and all rejection paths unchanged.
    U bytes=Version>=53 ? (20*t.R+7)/8 : t.data;
    if(n>=4096 && n<(1u<<20) && bytes+18*t.R<=64512){
        U g=0;
        while(g<t.R && t.word((tail+4*g)*8)<512)++g;
        if(g==t.R){
            if constexpr(Version>=53){
                // Each base is the sum of all previous region populations.
                U base=0;
                for(U r=0;r<t.R;r++){
                    t.set(20*r,20,base);
                    base+=t.word((tail+4*r)*8);
                }
                t.data=bytes;
            }
            // Erase old metadata and temporary counts in the payload range.
            __builtin_memset(t.a+t.data,0,18*t.R);
            return finish(std::true_type{});
        }
    }
}
return finish(std::false_type{});
}
enum Route { Plain, Direct, Folded };

// Simulate two cache mappings without reading outside a valid input.
// Sampling has no effect on correctness. The engine validates every key.
__attribute__((noinline)) inline Route choose(const U *a,U n,U K){
    if(n<4096 || n>16777215 || !K || K>65536) return Plain;
    U direct[32]{}, folded[32]{}, dh=0, fh=0, state=48;
    for(U i=0;i<1024;i++){
        state=1664525u*state+1013904223u;
        uint64_t frac=uint64_t(i)*65536+(state>>16);
        U g=a[(frac*n)>>26]/16;
        U &d=direct[g&31], &f=folded[(g^(g>>5)^(g>>10))&31];
        dh+=d==g+1;
        fh+=f==g+1;
        d=f=g+1;
    }
    if(std::max(dh,fh)<128) return Plain;
    return fh>dh+32 ? Folded : Direct;
}
template<U Version> __attribute__((noinline)) long adaptive(U *a,U n,U K){
    switch(choose(a,n,K)){
        case Direct: return engine<true,true,32,false,Version>(a,n,K);
        case Folded: return engine<true,true,32,true,Version>(a,n,K);
        default: return engine<true,true,0,false,Version>(a,n,K);
    }
}

// Caller owns the writable array. Returns -1 on rejection.
inline long sort(U *a, U n, U K) { return adaptive<58>(a,n,K); }
}
