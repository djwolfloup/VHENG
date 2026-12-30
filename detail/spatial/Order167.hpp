#pragma GCC push_options
#pragma GCC target("avx2,bmi2,popcnt")
namespace order167 {
using namespace std;
using U=unsigned;
using V=__m128i;using I=int16_t;using H=uint16_t;
inline V plusv(V a,V b){return _mm_add_epi16(a,b);}
inline V sub(V a,V b){return _mm_sub_epi16(a,b);}
inline V lo(V a,V b){return _mm_min_epi16(a,b);}
inline V hi(V a,V b){return _mm_max_epi16(a,b);}
inline V broadcast(int x){return _mm_set1_epi16(x);}
inline V push(V a,int x){return _mm_insert_epi16(_mm_slli_si128(a,2),x,0);}
template<class T>inline V load8(const T*p){
 if constexpr(sizeof(T)==1)return _mm_cvtepu8_epi16(_mm_loadl_epi64((const V*)p));
 else return _mm_loadu_si128((const V*)p);
}
inline void transpose(V*v){
 V a[8],b[8];
 for(int j=0;j<8;j+=2){
  a[j]=_mm_unpacklo_epi16(v[j],v[j+1]);a[j+1]=_mm_unpackhi_epi16(v[j],v[j+1]);
 }
 for(int j=0;j<8;j+=4)for(int k=0;k<2;k++){
  b[j+2*k]=_mm_unpacklo_epi32(a[j+k],a[j+k+2]);
  b[j+2*k+1]=_mm_unpackhi_epi32(a[j+k],a[j+k+2]);
 }
 for(int j=0;j<4;j++){
  v[2*j]=_mm_unpacklo_epi64(b[j],b[j+4]);v[2*j+1]=_mm_unpackhi_epi64(b[j],b[j+4]);
 }
}
template<int K,class T>inline void skew(V*v,const T*p,int s){
 for(int j=0;j<K;j++)v[j]=load8(p+j*(s-2));
 for(int j=K;j<8;j++)v[j]=broadcast(0);
 transpose(v);
}
inline V gt(V a,V b){return _mm_cmpgt_epi16(a,b);}
inline V eq(V a,V b){return _mm_cmpeq_epi16(a,b);}
inline V choose(V m,V a,V b){return _mm_blendv_epi8(b,a,m);}
inline V mul(V a,int x){return _mm_mullo_epi16(a,broadcast(x));}
inline V grade(V d,V shift,V weak,V strong){
 V n=_mm_srl_epi16(_mm_abs_epi16(d),shift);
 V v=sub(sub(sub(lo(n,broadcast(1)),gt(n,broadcast(1))),gt(n,weak)),gt(n,strong));
 return _mm_sign_epi16(v,d);
}
inline V packed(V e,bool ten){
 V v=_mm_sign_epi16(broadcast(ten?16:1),e);
 if(!ten)return v;
 V n=_mm_abs_epi16(e);
 for(int a=1;a<256;a*=2)v=sub(v,gt(n,broadcast(a-1)));
 return v;
}
template<class T>struct Data{
 int w,h,s,c;U plane,scale,wide,odd;
 vector<T> out,ref;
 vector<I> history;
 const Bytes&tiles;
 int tile=0;
 bool first=true;
 int at(int y)const{return (y+1)*s+16;}
 bool temporal(int,int x)const{return !tiles.empty()&&tile_bit(tiles,tile+x/16);}
};

template<bool P,bool primary,bool direct,unsigned depth,class T,class Emit>
__attribute__((noinline))void band(Data<T>&b,ValueModels<depth>&model,Stripes&adaptive,Emit emit,H*pairPrice,H*signPrice){
 using Miss=LumaMiss<T>;
 const int y=0;

 constexpr bool ten=sizeof(T)==2;
 V zero=broadcast(0),l=zero,d=zero,lr=zero,dr=zero,prior=zero,priorR=zero;
 V lane=_mm_setr_epi16(0,2,4,6,8,10,12,14);
 V h1=zero,h2=zero;
 V shift=_mm_cvtsi32_si128(b.scale*2),weak=broadcast(ten||b.wide?5:3),strong=broadcast(ten||b.wide?23:11);
 V par=_mm_setr_epi16(0,b.odd,0,b.odd,0,b.odd,0,b.odd);
 V even=zero;int rows=min(b.h-y,8);
 for(int x=0;x<=b.w+8;x+=8){
  int i=b.at(y)+x;
  bool cur=P&&x<b.w&&b.temporal(y,x),prev=P&&x>=16&&b.temporal(y,(x&~15)-1);
  V r[8],samples[8],signKeys[8],pairKeys[8];skew<8>(samples,&b.out[i],b.s);

  if constexpr(P)skew<8>(r,&b.ref[i],b.s);
  for(int k=0;k<8;k++){
   int col=x+k;
   V t=push(prior,b.out[i-b.s+k]),ll=l,tt=t,dd=d,rr=zero;
   V ar=push(l,b.out[i-b.s+k+1]);
   if constexpr(P){
    V m=choose(gt(lane,broadcast((x&15)+k)),broadcast(-int(prev)),broadcast(-int(cur)));
    V tr=push(priorR,b.ref[i-b.s+k]);
    ll=sub(l,_mm_and_si128(m,lr));tt=sub(t,_mm_and_si128(m,tr));dd=sub(d,_mm_and_si128(m,dr));
    ar=sub(ar,_mm_and_si128(m,push(lr,b.ref[i-b.s+k+1])));
    rr=_mm_and_si128(m,r[k]);dr=tr;priorR=lr;lr=r[k];
   }
   V g=sub(tt,dd),h=sub(dd,ll);
   V pred=lo(hi(plusv(ll,g),lo(ll,tt)),hi(ll,tt));
   if constexpr(P)pred=lo(hi(plusv(pred,rr),zero),broadcast(b.c));
   if(col>=b.w-1)ar=choose(eq(lane,broadcast(col-b.w+1)),tt,ar);
   V key=plusv(mul(grade(sub(ar,tt),shift,weak,strong),81),
        plusv(mul(grade(g,shift,broadcast(3),broadcast(11)),9),grade(h,shift,broadcast(3),broadcast(11))));
   if(col<16)key=choose(eq(lane,broadcast(col)),broadcast(367),key);
   if(b.first)key=_mm_insert_epi16(key,365+(col!=0),0);
   V residual;{
    V top=push(h2,b.history[col+16]);
    V ls=ten?_mm_srai_epi16(h1,4):h1,ts=ten?_mm_srai_epi16(top,4):top;
    V orient=plusv(ls,mul(ts,3)),neg=gt(zero,key);
    V o=plusv(broadcast(4),sub(_mm_xor_si128(orient,neg),neg));
    V base=mul(_mm_abs_epi16(key),9);
    V sk=plusv(base,o);
    V mk=ten?plusv(base,hi(_mm_and_si128(h1,broadcast(15)),_mm_and_si128(top,broadcast(15)))):sk;
    V zk=plusv(mk,par);
    V inv=b.plane?neg:_mm_xor_si128(neg,eq(o,zero));

    int first=max(0,(col-b.w)/2+1);
    if(col<b.w)first=0;
    int last=min(rows,col/2+1);

    residual=sub(samples[k],pred);
    V exact=eq(residual,zero);
    if(!(k&1)){
     even=sub(_mm_slli_epi16(zk,2),_mm_andnot_si128(exact,broadcast(-2)));
    }else{
     V pairs=sub(even,_mm_andnot_si128(exact,broadcast(-1)));
     if constexpr(primary)pairKeys[k/2]=pairs;
     alignas(16) H z[8];_mm_store_si128((V*)z,pairs);
     for(int j=first;j<last;j++){
      unsigned a=z[j]>>2,sym=z[j]&3;
      if constexpr(direct)model.direct.front().record((primary?direct153::maps[ten][0]:model.secondary_map)[a],sym);
      else adaptive.next().pair(model.pairs[a],sym);

     }
    }
    V actual=_mm_abs_epi16(residual);
    V label=_mm_xor_si128(inv,gt(zero,residual));
    V inferred=gt(actual,lo(pred,sub(broadcast(b.c),pred)));
    V flags=_mm_or_si128(_mm_and_si128(label,broadcast(4)),_mm_andnot_si128(inferred,broadcast(1)));
    V cls=ten?sub(mk,base):zero;
    V recent=plusv(cls,mul(o,Miss::stride));
    alignas(16) H ctxs[8],mags[8],codes[8];
    _mm_store_si128((V*)ctxs,_mm_abs_epi16(key));
    _mm_store_si128((V*)mags,actual);
    _mm_store_si128((V*)codes,_mm_or_si128(recent,_mm_slli_epi16(flags,8)));
    if constexpr(primary){
      V prices=_mm_or_si128(_mm_slli_epi16(sk,1),_mm_srli_epi16(label,15));
      prices=_mm_or_si128(prices,_mm_or_si128(exact,inferred));
      signKeys[k]=prices;
    }
    U mask=((1u<<last)-(1u<<min(first,last))) & ~_pext_u32(_mm_movemask_epi8(exact),0x5555);
    while(mask){
     unsigned j=std::countr_zero(mask);mask&=mask-1;
     Miss miss{ctxs[j],T(mags[j]),uint8_t(codes[j]),uint8_t(codes[j]>>8)};
     emit(miss);
    }
    h2=h1;h1=packed(residual,ten);
    b.history[col+2]=I(_mm_extract_epi16(h1,7));
   }
   d=t;prior=l;l=samples[k];
  }
  if constexpr(primary){
    // Each lane starts two columns later. Padding keeps both end stores local.
    transpose(signKeys);
    for(int j=0;j<rows;j++)
      _mm_storeu_si128((V*)(signPrice+16+x+j*(b.s-2)),signKeys[j]);
    for(int k=4;k<8;k++)pairKeys[k]=zero;
    transpose(pairKeys);
    for(int j=0;j<rows;j++)
      _mm_storel_epi64((V*)(pairPrice+8+x/2+j*(b.s/2-1)),pairKeys[j]);
  }
 }
}


// Update in raster order, as the 166 tile scorer expects. The emitted streams
// retain their own adaptive counts in stagger order.
template<unsigned depth,bool trial>
void price_rows(Data<Pixel<depth>>& b,ValueModels<depth>& model,Streams& streams,const H* pairs,const H* signs){
 constexpr unsigned limit=depth==10?256:1024;
 for(int j=0;j<b.h;j++){
    auto z=pairs+8+j*b.s/2;
    for(int x=0;x<b.w/2;x++){
        auto& p=model.pairs[z[x]>>2];
        if constexpr(trial)streams.zero().pair(p,z[x]&3);
        else p.template update<true>(z[x]&3);
    }
    auto a=signs+16+j*b.s;
    for(int x=0;x<b.w;x+=16){
        // 0xffff denotes an exact prediction or an inferred sign. Every real
        // price key is below 2^15. Visit the high byte of each active word.
        auto v=_mm256_loadu_si256((const __m256i*)(a+x));
        U active=~U(_mm256_movemask_epi8(v))&0xaaaaaaaau;
        while(active){
            U key=a[x+std::countr_zero(active)/2];active&=active-1;
            auto& p=model.sign_probabilities[key>>1];
            if constexpr(trial)streams.error().code(p,key&1,256);
            else {
                // The lower 16 bits cannot carry before rescaling.
                uint32_t c=std::bit_cast<uint32_t>(p)+(0x10001u-(key&1));
                if(c>=(limit<<16)) [[unlikely]] p.update(key&1,limit);
                else p=std::bit_cast<Probability>(c);
            }
        }
    }
 }
}
}
#pragma GCC pop_options
