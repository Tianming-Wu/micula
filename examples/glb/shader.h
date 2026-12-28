#pragma once
namespace preview {
constexpr char shader[]=R"(
cbuffer Scene {
    row_major float4x4 projection;
    float3 R; float radius;
    float3 U; float normalScale;
    float3 F; float mode;
    float3 pivot; float ortho;
    float4 baseFactor;
    float metallic; float roughness; float maps; float pad;
}
Texture2D baseMap, normalMap, mrMap;
SamplerState filtering;
struct Vertex { float3 p:POSITION; float3 n:NORMAL; float2 uv:TEXCOORD; float4 t:TANGENT; };
struct Pixel { float4 pos:SV_Position; float3 n:NORMAL; float2 uv:TEXCOORD; float4 t:TANGENT; float3 view:TEXCOORD1; };
float3 rotate(float3 v) { return float3(dot(R,v),dot(U,v),dot(F,v)); }
Pixel vs(Vertex v) {
    Pixel o;
    float3 p=rotate(v.p-pivot)+float3(0,0,radius);
    o.pos=mul(float4(p,1),projection);
    o.n=rotate(v.n); o.t=float4(rotate(v.t.xyz),v.t.w);
    o.uv=v.uv;
    o.view=ortho ? float3(0,0,-1) : -p;
    return o;
}
float3 light(float3 n,float3 v,float3 l,float3 radiance,float3 albedo,float m,float rough) {
    float3 h=normalize(v+l);
    float nl=saturate(dot(n,l)), nv=max(.001,saturate(dot(n,v))), nh=saturate(dot(n,h));
    float a2=pow(rough,4);
    float denom=nh*nh*(a2-1)+1;
    float D=a2/(3.141593*denom*denom);
    float3 f0=lerp(float3(.04,.04,.04),albedo,m);
    float3 fresnel=f0+(1-f0)*pow(1-saturate(dot(h,v)),5);
    float vis=.5/max(.0001,nl*sqrt(nv*nv*(1-a2)+a2)+nv*sqrt(nl*nl*(1-a2)+a2));
    return radiance*nl*((1-fresnel)*(1-m)*albedo/3.141593+D*vis*fresnel);
}
float3 encode(float3 c) {
    c=saturate(c);
    return lerp(12.92*c,1.055*pow(c,1/2.4)-.055,step(.0031308,c));
}
float4 ps(Pixel p):SV_Target {
    float3 base=baseMap.Sample(filtering,p.uv).rgb*baseFactor.rgb;
    float3 tex=normalMap.Sample(filtering,p.uv).xyz*2-1;
    float2 mr=mrMap.Sample(filtering,p.uv).bg*float2(metallic,roughness);
    float3 n=normalize(p.n);
    float3 tangent=p.t.xyz-dot(p.t.xyz,n)*n;
    if (dot(tangent,tangent)>1e-8 && normalScale>0) {
        tangent=normalize(tangent);
        float3 b=cross(n,tangent)*p.t.w;
        n=normalize(n*tex.z+normalScale*(tangent*tex.x+b*tex.y));
    }
    if (mode==1) return float4(encode(base),1);
    if (mode==2) return float4(n*.5+.5,1);
    if (mode==3) return float4(mr.xxx,1);
    if (mode==4) return float4(mr.yyy,1);
    float m=maps?saturate(mr.x):0, rough=maps?clamp(mr.y,.12,1):.65;
    float3 v=normalize(p.view);
    float3 c=base*lerp(float3(.20,.19,.22),float3(.45,.50,.60),n.y*.5+.5)*(1-.65*m);
    c+=light(n,v,normalize(float3(-.65,.9,-.8)),float3(2.7,2.45,2.24),base,m,rough);
    c+=light(n,v,normalize(float3(.8,.35,-.7)),float3(1.05,1.22,1.5),base,m,rough);
    c+=light(n,v,normalize(float3(.4,.8,.72)),float3(2.15,1.87,1.75),base,m,rough);
    // A soft shoulder for highlights, preserving darker base colors.
    float3 over=max(0,c-.68);
    return float4(encode(min(c,.68)+over/(1+over/.32)),1);
}
)";
}
