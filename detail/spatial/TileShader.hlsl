Buffer<uint> cur : register(t0);
Buffer<uint> prev : register(t1);
Buffer<int> price : register(t2);
RWBuffer<int2> scores : register(u0);
cbuffer Geometry : register(b0) { uint width, height, columns; int ceiling; }
groupshared int2 lane[256];
int2 samplePair(uint i) {
    int n = int(cur[i]);
    return int2(n,n-int(prev[i]));
}
[numthreads(16,16,1)]
void main(uint3 t:SV_DispatchThreadID,uint3 tile:SV_GroupID,uint j:SV_GroupIndex) {
    uint x=t.x,y=t.y,i=x+y*width;
    int2 pair=0;
    if(x<width && y<height) {
        int2 n=samplePair(i);
        int2 l=x?samplePair(i-1):0;
        int2 a=y?samplePair(i-width):0;
        int2 d=x&&y?samplePair(i-width-1):0;
        int2 p=clamp(l+a-d,min(l,a),max(l,a));
        p.y=clamp(n.x-n.y+p.y,0,ceiling);
        int2 e=abs(n-int2(p.x,p.y));
        pair=int2(price[e.x],price[abs(n.x-p.y)]);
    }
    lane[j]=pair;
    GroupMemoryBarrierWithGroupSync();
    if(j<16) {
        int2 s=0;
        [unroll] for(uint k=0;k<16;k++) s+=lane[16*j+k];
        lane[16*j]=s;
    }
    GroupMemoryBarrierWithGroupSync();
    if(j==0) {
        int spatial=0,temporal=-1;
        [unroll] for(uint r=0;r<16;r++) spatial+=lane[16*r].x;
        int limit=spatial-16*int(min(16u,width-x)*min(16u,height-y));
        if(limit>=0) {
            temporal=0;
            [unroll] for(uint q=0;q<16;q++)
                if(temporal<=limit) temporal+=lane[16*q].y;
        }
        scores[tile.y*columns+tile.x]=int2(spatial,temporal);
    }
}
