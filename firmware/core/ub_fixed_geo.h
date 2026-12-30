/* Experimental integer geo/solar implementation, Q30 Cartesian values and binary turns.
 * Separate compile-time path; no change to coordinate, config, or APRS wire formats. */
#define FX_ONE (1073741824)
#define FX_QTR (1073741824u)
#define FX_HALF (2147483648u)
static const uint32_t fx_angles[31] = {536870912,316933406,167458907,85004756,42667331,21354465,10679838,5340245,2670163,1335087,667544,333772,166886,83443,41722,20861,10430,5215,2608,1304,652,326,163,81,41,20,10,5,3,1,1};
static int32_t fx_mul(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b + (1ll<<29)) >> 30); }
static int32_t fx_clamp(int32_t x) { return x < -FX_ONE ? -FX_ONE : x > FX_ONE ? FX_ONE : x; }
static uint32_t fx_turn(int32_t u) { return (uint32_t)(((int64_t)u * 4294967296ll) / 216000000ll); }
static uint32_t fx_half_turn(int32_t u) { return (uint32_t)(((int64_t)u * 2147483648ll) / 216000000ll); }
static void fx_sincos(uint32_t a, int32_t *s, int32_t *c)
{
    if (!(a & (FX_QTR-1u))) { *s = a == FX_QTR ? FX_ONE : a == FX_QTR*3u ? -FX_ONE : 0; *c = !a ? FX_ONE : a == FX_HALF ? -FX_ONE : 0; return; }
    int32_t z = (int32_t)a, x = 652032874, y = 0;
    int neg = z > (int32_t)FX_QTR || z < -(int32_t)FX_QTR;
    if (neg) z = (int32_t)(a - FX_HALF);
    for (uint32_t i = 0; i < 31; i++) {
        int32_t ox=x;
        if (z >= 0) { x -= y >> i; y += ox >> i; z -= (int32_t)fx_angles[i]; }
        else { x += y >> i; y -= ox >> i; z += (int32_t)fx_angles[i]; }
    }
    *s=fx_clamp(neg ? -y : y); *c=fx_clamp(neg ? -x : x);
}
static uint32_t fx_atan(int32_t y, int32_t x)
{
    if (!y) return x < 0 ? FX_HALF : 0u;
    if (!x) return y < 0 ? FX_QTR*3u : FX_QTR;
    uint32_t z = 0;
    if (x < 0) { x=-x; y=-y; z=FX_HALF; }
    while (x < (1<<27) && y > -(1<<27) && y < (1<<27)) { x*=2; y*=2; }
    /* Magnitude is no more than sqrt(2)*Q30 in callers; scale large vectors to prevent overflow. */
    if (x > FX_ONE/2 || y > FX_ONE/2 || y < -FX_ONE/2) { x >>= 1; y >>= 1; }
    for(uint32_t i=0;i<31;i++) {
        int32_t ox=x;
        if (y>0) { x+=y>>i; y-=ox>>i; z+=fx_angles[i]; }
        else if(y<0) { x-=y>>i; y+=ox>>i; z-=fx_angles[i]; }
        else break;
    }
    return z;
}
static uint32_t fx_sqrt(uint64_t a)
{
    uint64_t res=0, bit=1ull<<62;
    while(bit>a) bit>>=2;
    while(bit){ if(a>=res+bit){a-=res+bit;res=(res>>1)+bit;}else res>>=1;bit>>=2; }
    return (uint32_t)res;
}
static int32_t fx_sin(uint32_t a) { int32_t s,c;fx_sincos(a,&s,&c);return s; }
/* Same spherical haversine as the old implementation; keep the squares in Q60 to preserve metre-scale distances. */
static uint32_t fx_dist(int32_t la1,int32_t lo1,int32_t la2,int32_t lo2)
{
    int32_t s,c1,c2;fx_sincos(fx_turn(la1),&s,&c1);fx_sincos(fx_turn(la2),&s,&c2);
    int32_t u=fx_sin(fx_half_turn(la2-la1)),v,cv,opp=fx_sin(fx_half_turn(la2+la1));
    fx_sincos(fx_half_turn(lo2-lo1),&v,&cv);
    int64_t cp=(int64_t)c1*c2; if(cp<0)cp=0;
    int32_t root=(int32_t)fx_sqrt((uint64_t)cp), w=fx_mul(v,root), cw=fx_mul(cv,root);
    /* Compute complementary haversine directly: avoids loss of precision near antipodal points. */
    uint64_t h=(uint64_t)((int64_t)u*u)+(uint64_t)((int64_t)w*w), hc=(uint64_t)((int64_t)opp*opp)+(uint64_t)((int64_t)cw*cw), one=1ull<<60;
    if(h>one)h=one;
    if(hc>one)hc=one;
    uint32_t a=fx_atan((int32_t)fx_sqrt(h),(int32_t)fx_sqrt(hc));
    if(a>=FX_HALF)a=0; /* quantization at angle zero must not wrap into a full turn */
    if(a>FX_QTR)a=FX_QTR;
    return (uint32_t)(((uint64_t)a*40030229u+(1ull<<30))>>31);
}
static uint32_t fx_bearing(int32_t la1,int32_t lo1,int32_t la2,int32_t lo2)
{
    int32_t s1,c1,s2,c2,sd,cd;fx_sincos(fx_turn(la1),&s1,&c1);fx_sincos(fx_turn(la2),&s2,&c2);fx_sincos(fx_turn(lo2-lo1),&sd,&cd);
    int32_t y=fx_mul(sd,c2),x=fx_mul(c1,s2)-fx_mul(fx_mul(s1,c2),cd);
    uint32_t a=fx_atan(y,x);return (uint32_t)(((uint64_t)a*360u+(1ull<<31))>>32)%360u;
}
/* Compute sine of elevation directly by dot product of sun and local zenith vectors.
 * Split whole days/remainder for the sidereal angle to avoid signed 64-bit overflow. */
static int32_t fx_solar(uint32_t ut,int32_t lat,int32_t lon)
{
    int64_t dt=(int64_t)ut-946728000ll, d=dt/86400ll, rem=dt%86400ll;
    uint32_t L=(uint32_t)(3346018133ll+d*11759232ll+rem*11759232ll/86400ll);
    uint32_t g=(uint32_t)(4265475187ll+d*11758670ll+rem*11758670ll/86400ll);
    uint32_t lam=L+(uint32_t)fx_mul(fx_sin(g),22846840)+(uint32_t)fx_mul(fx_sin(g*2u),238609);
    uint32_t ep=(uint32_t)(279638162ll-d*5ll-rem*5ll/86400ll);
    uint32_t lst=(uint32_t)(3346025510ll+d*11759231ll+rem*4306726527ll/86400ll)+fx_turn(lon);
    int32_t sl,cl,se,ce,st,ct,sp,cp;fx_sincos(lam,&sl,&cl);fx_sincos(ep,&se,&ce);fx_sincos(lst,&st,&ct);fx_sincos(fx_turn(lat),&sp,&cp);
    int32_t v=fx_mul(cp,fx_mul(ct,cl)+fx_mul(st,fx_mul(ce,sl)))+fx_mul(sp,fx_mul(se,sl));
    return fx_clamp(v);
}
