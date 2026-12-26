from pathlib import Path as P
import re,sys
root=P(sys.argv[1])
s=P(sys.argv[2]).read_text()
extra='#if defined(__x86_64__) || defined(_M_X64)\nnamespace wjr::math {\n'
for name,fn in [('sub','_subborrow_u64'),('add','_addcarry_u64')]:
 t=(root/'wjr/math'/f'{name}.hpp').read_text()
 for kind in ['fallback_'+name+'c',name+'c']:
  i=t.index('T '+kind+'(')
  a=t.rindex('template <',0,i)
  j=t.index('\n}',i)+2
  f=t[a:j].replace('fallback_'+name+'c','candidate_fallback_'+name+'c')
  if kind.startswith('fallback'):
   k=f.index('{')+1
   f=f[:k]+'''
    if constexpr (std::is_same_v<T,uint64_t>) {
        if (!std::is_constant_evaluated()) {
            unsigned long long value;
            c_out = static_cast<U>(INTR(static_cast<unsigned char>(c_in),a,b,&value));
            return static_cast<T>(value);
        }
    }
'''.replace('INTR',fn)+f[k:]
  else:
   f=f.replace('T '+kind+'(', 'T candidate_'+kind+'(')
  extra+=f+'\n'
extra+='}\n#else\n#error x86-64 only\n#endif\n'
i=s.index('template <bool sub')
j=s.index('static_assert',i)
s=s[:i]+extra+'''template<bool sub,int impl> WJR_INTRINSIC_CONSTEXPR U op(U a,U b,U ci,U& co){
'''+''.join(f'if constexpr(impl=={i}){{if constexpr(sub)return wjr::math::{p}subc(a,b,ci,co);else return wjr::math::{p}addc(a,b,ci,co);}}\n' for i,p in enumerate(['','fallback_','candidate_fallback_','candidate_']))+'}\n'+s[j:]
s=s.replace('M == 3 ? 0 : M','M').replace('intrinsic,first','fallback_intrinsic,wjr_with_fallback_intrinsic')
s=re.sub(r'return (op<[^\n]+?\)) \+ cf;',r'auto tmp = \1;return tmp + cf;',s)
s=s.replace('PROBE(false, 2, ia_)','PROBE(false, 2, ia_)\nPROBE(true, 3, cs_)\nPROBE(false, 3, ca_)')
P('audit.cpp').write_text(s,newline='\n')
