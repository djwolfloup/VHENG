#pragma GCC push_options
#pragma GCC target("avx2,bmi2,popcnt")
namespace wave166 {
using namespace std;
using namespace spatial70::magnitude_codec;
using B=uint8_t;using U=unsigned;
inline void check(bool ok){if(!ok)throw runtime_error("Invalid staggered packet");}
struct Packet{span<const B> z,s,m,low;};
struct State{vector<entropy::Probability>&sign;vector<entropy::Pair>&pair;vector<direct153::Bank>&direct;};
struct Header{bool ext;U bits,ceiling;};
struct Group{const Grid&grid;const Row*tail;};
template<int N,bool P>struct RangeSet{
 vector<entropy::RangeDecoder<P>> s;
 void init(span<const B> b){
  size_t off=4*(N-1);check(b.size()>=off+5*N);s.reserve(N);
  for(int j=0;j<N;j++){
   size_t size=j+1<N?word(b.data()+4*j):b.size()-off;
   check(off+size<=b.size());s.emplace_back(span<const B>(b.data()+off,size));off+=size;
  }
 }
 void finish(){for(auto&d:s)d.finish();}
};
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
template<int K,class T>inline void storek(T*p,V a){
 if constexpr(sizeof(T)==1)a=_mm_packus_epi16(a,a);
 memcpy(p,&a,K*sizeof(T));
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
template<int Z,int N,bool direct,bool chroma,bool ten>struct Decoder{
 const Header& h;const Group& g;const Packet& b;State& st;const B* ids;const B* pop;
 optional<direct153::Reader> rd;RangeSet<Z,true> az;RangeSet<Z,chroma> signs;
 U vs[Z]{};
 uint64_t states[N];
 size_t cur;U used=0,mi=0,si=0,zi=0;
 Decoder(const Header& h,const Group&g,const Packet&b,State&st,const B* ids,const B* pop):h(h),g(g),b(b),st(st),ids(ids),pop(pop),cur(b.m.size()){
  if constexpr(direct){
   rd.emplace(b.z,st.direct,nullptr);vs[0]=rd->state;
   for(int i=1;i<Z;i++)vs[i]=rd->get(8);
  }else az.init(b.z);
  signs.init(b.s);memcpy(states,b.m.data(),sizeof states);for(auto x:states)check(x>=lower&&x<(lower<<32));
 }
 inline __attribute__((always_inline)) U pair(U k){
  U i=zi++&(Z-1);
  if constexpr(direct){
   auto& row=rd->rows[pop[k]];U&v=vs[i];U sym=row.sym[v];v=row.base[v]+rd->get(row.nb[v]);return sym;
  }else return az.s[i].pair(st.pair[k]);
 }
 inline __attribute__((always_inline)) U next(const Row&r){
  auto&x=states[mi++&(N-1)];U f=x&(scale-1),m=r.first[f>>12];
  while(r.end[m]<=f)++m;
  x=(r.end[m]-r.end[m-1])*(x>>precision)+f-r.end[m-1];
  if(x<lower){if(cur<sizeof states+4)throw runtime_error("magnitude underflow");cur-=4;x=(x<<32)|word(b.m.data()+cur);}
  return m;
 }
 inline __attribute__((always_inline)) int error(U k,U sk,U p){
  U m=next(g.grid[ids[k]&127]);
  if constexpr(ten)if(h.ext&&m==255){
   U v=next(*g.tail),q=v>>h.bits,n=q?q-1:0;
   check(n<=15&&used+n<=b.low.size()*8);
   U d=0;for(U j=0;j<n;j++,used++)d|=U((b.low[used>>3]>>(used&7))&1)<<j;
   m=254+((v-(n<<h.bits))<<n)+d;
  }
  U up=h.ceiling-p;bool neg=m>up;
  if(m>max(p,up))throw runtime_error("limits");
  if(!neg&&m<=p){
   auto&prob=st.sign[sk&16383];bool bit=signs.s[si++&(Z-1)].code(prob,false,ten?256:1024);
   neg=bit^(sk>>15);
  }
  return neg?-int(m):int(m);
 }
 void finish(){
  if constexpr(direct){for(auto v:vs)check(!v);rd->state=0;rd->finish();}else az.finish();
  signs.finish();check(cur==sizeof states&&(used+7)/8==b.low.size());for(auto x:states)check(x==lower);
 }
};
template<class T>struct Data{
 int w,h,s,c;U plane,scale,wide,odd;
 vector<T> out,ref;
 vector<I> history;
 const InputBytes&tiles;
 int tile=0;
 bool first=true;
 int at(int y)const{return (y+1)*s+16;}
 bool temporal(int,int x)const{return !tiles.empty()&&tile_bit(tiles,tile+x/16);}
};

template<bool P,class T,class Decoder>__attribute__((noinline))void band(Data<T>&b,int y,Decoder&dec){
 constexpr bool ten=sizeof(T)==2;
 V zero=broadcast(0),l=zero,d=zero,lr=zero,dr=zero,prior=zero,priorR=zero;
 V lane=_mm_setr_epi16(0,2,4,6,8,10,12,14);
 V h1=zero,h2=zero;
 V shift=_mm_cvtsi32_si128(b.scale*2),weak=broadcast(ten||b.wide?5:3),strong=broadcast(ten||b.wide?23:11);
 V par=_mm_setr_epi16(0,b.odd,0,b.odd,0,b.odd,0,b.odd);
 U second=0;int rows=min(b.h-y,8);
 for(int x=0;x<=b.w+8;x+=8){
  int i=b.at(y)+x;
  bool cur=P&&x<b.w&&b.temporal(y,x),prev=P&&x>=16&&b.temporal(y,(x&~15)-1);
  V r[8],out[8];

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
    U active=0;
    if(!(k&1)){
     alignas(16) H z[8];_mm_store_si128((V*)z,zk);
     U bits=0;
     if(first==0&&last==8){
       for(U j=0;j<8;j++)bits|=dec.pair(z[j])<<(2*j);
     }else for(int j=first;j<last;j++)bits|=dec.pair(z[j])<<(2*j);
     active=_pext_u32(bits,0xaaaa);second=_pext_u32(bits,0x5555);
    }else active=second;
    alignas(16) H mags[8],signs[8],preds[8];alignas(16) I errors[8]={};
    _mm_store_si128((V*)mags,mk);
    _mm_store_si128((V*)signs,_mm_or_si128(sk,_mm_slli_epi16(inv,15)));
    _mm_store_si128((V*)preds,pred);
    for(;active;active&=active-1){
     U j=countr_zero(active);
     errors[j]=dec.error(mags[j],signs[j],preds[j]);
    }
    residual=_mm_load_si128((V*)errors);
    h2=h1;h1=packed(residual,ten);
    b.history[col+2]=I(_mm_extract_epi16(h1,7));
   }
   d=t;prior=l;l=out[k]=plusv(pred,residual);
  }
  transpose(out);
  for(int j=0;j<8;j++)storek<8>(&b.out[i+j*(b.s-2)],out[j]);
 }
}
template<bool primary,bool direct,unsigned depth>
void restore(Plane<depth>& native,const InputPacket& packet,Shape shape,Region region,ValueState<depth>& model,
 const Plane<depth>& ref,const InputBytes& tiles,int ceiling,const DecodeTables& tables,U plane){
 using T=Pixel<depth>;
 int w=region.width,s=w+32;
 Data<T>b{w,0,s,ceiling,plane,model.relative_steps,model.shifted_bytes,model.odd_row_offset,
  vector<T>(size_t(9)*s),vector<T>(size_t(9)*s),vector<I>(s+32),tiles};
 span<const B> e(packet.errors),low;
 check(e.size()>=4+68+64);
 if(tables.extension){
   U len=word(e.data()+e.size()-4);
   check(len<=e.size()-4-4-68-64);
   low=e.subspan(e.size()-4-len,len);e=e.first(e.size()-4-len);
 }
 U n=word(e.data());
 check(n>=68&&n<=e.size()-4-64&&(e.size()-4-n)%4==0);
 Packet pk{packet.zeros,e.subspan(4,n),e.subspan(4+n),low};
 if constexpr(direct)check(pk.z.size()>=4);
 Header header{bool(tables.extension),tables.bits,U(ceiling)};
 Group group{tables.grid.at(plane!=0),tables.extension.get()};
 State st{model.sign_probabilities,model.pairs,model.direct};
 Decoder<8,8,direct,!primary,depth==10> dec(header,group,pk,st,tables.ids.data()+key(plane,0,0),
   primary?direct153::maps[depth==10][0]:model.secondary_map);
 for(int y=region.y;y<region.end_row;y+=8){
  b.first=y==region.y;b.h=min(region.end_row-y,8);
  b.tile=(y/16)*shape.cols+region.x/16;
  bool temporal=false;
  for(int x=0;x<w;x+=16)if(b.temporal(0,x)){temporal=true;break;}
  auto src=size_t(y)*shape.w+region.x;
  if(!b.first)copy_n(native.data()+src-shape.w,w,b.out.data()+16);
  if(temporal){
   check(ref.size()==native.size());
   for(int j=b.first?0:-1;j<b.h;j++)
    copy_n(ref.data()+size_t(y+j)*shape.w+region.x,w,b.ref.data()+b.at(j));
   band<true>(b,0,dec);
  }else band<false>(b,0,dec);
  for(int j=0;j<b.h;j++)copy_n(b.out.data()+b.at(j),w,native.data()+src+size_t(j)*shape.w);
 }
 dec.finish();
}

}
#pragma GCC pop_options
