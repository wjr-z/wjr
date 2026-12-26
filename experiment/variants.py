v1=mul.replace('cf2 = cf + addc_n(p1, p0, p2, l);','cf2 = addc_n(p1, p0, p2, l);').replace('cf += addc_sz(p2, p2, l, p3, rn + rm - l);','cf += addc_sz(p2, p2, l, p3, rn + rm - l, cf);').replace('cf += addc_sz(p2, p2, l, p3, rn * 2 - l);','cf += addc_sz(p2, p2, l, p3, rn * 2 - l, cf);')
s=(root/'include/wjr/biginteger/detail/sub.hpp').read_text()
s=s[s.index('WJR_INTRINSIC_CONSTEXPR ssize_t abs_subc_n('):s.index('WJR_INTRINSIC_CONSTEXPR ssize_t abs_subc_s_pos(')]
s=s[:s.index('    uint64_t hi;')]+"""    const bool neg = src0[idx-1]<src1[idx-1];
    (void)subc_n(dst,neg?src1:src0,neg?src0:src1,idx);
    return neg?-1:1;
}
"""+s[s.index('WJR_INTRINSIC_CONSTEXPR ssize_t abs_subc_s1('):]
s=s.replace('abs_subc_','trial_')
i=mul.index('void toom22_mul_s(')
j=mul.index('void toom32_mul_s(')
v2=mul[:i]+'namespace math {\n'+s+'\n}\n'+mul[i:j].replace('abs_subc_','math::trial_')+mul[j:]
i=mul.index('        if (!neg0)',mul.index('// W1 = (W1 - W2) >> 1',j))
j=mul.index('        cf1 >>= 1;',i)
v3=mul[:i]+"""        auto half = [&]<bool minus>() {
            uint8_t c=0;
            auto next = [&](size_t i) {
                if constexpr (minus) return subc_cc(w1p[i],w2p[i],c,c);
                else return addc_cc(w1p[i],w2p[i],c,c);
            };
            auto prev=next(0);
            WJR_UNROLL(4)
            for(size_t i=1;i<2*l;++i){
                auto x=next(i);
                w1p[i-1]=(prev>>1)|(x<<63);
                prev=x;
            }
            if constexpr(minus) cf1-=cf2+c;
            else cf1+=cf2+c;
            w1p[2*l-1]=(prev>>1)|(cf1<<63);
        };
        if(!neg0)half.template operator()<true>();
        else half.template operator()<false>();
"""+mul[j:]
i=base.index('        if (!neg1)',base.index('void toom_interpolation_5p_s('))
j=base.index('        cf3 /= 3;',i)
v4=base[:i]+"""        auto third = [&]<bool minus>() {
            uint8_t c=0;
            uint64_t state=0;
            WJR_UNROLL(4)
            for(size_t i=0;i<2*l;++i){
                uint64_t word,hi,borrow;
                if constexpr(minus)word=subc_cc(w3p[i],w1p[i],c,c);
                else word=addc_cc(w3p[i],w1p[i],c,c);
                const auto lo=mul(word,UINT64_MAX/3,hi);
                const auto q=subc(state,lo,0,borrow);
                state=q-hi-borrow;
                w3p[i]=q;
            }
            if constexpr(minus)cf3-=cf1+c;
            else cf3+=cf1+c;
        };
        if(!neg1)third.template operator()<true>();
        else third.template operator()<false>();
"""+base[j:]
