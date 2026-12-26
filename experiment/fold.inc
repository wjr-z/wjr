    }

    // Write A = f(0), D = f(inf) in base B = 2^(64*l). A_hi - D_lo
    // occurs with opposite signs at B and B^3. Reuse it at both offsets.
    const size_t tail = rn + rm - l;
    const uint64_t borrow = subc_n(dst + l, dst + l, w3p, l);
    cf2 += borrow - subc_n(dst + 2 * l, w2p, dst, 2 * l);
    cf1 -= subc_sz(w1p + l, w1p + l, l, w3p + l, tail, borrow);
    cf1 += addc_n(dst + l, dst + l, w1p, 2 * l);
    cf2 += addc_1(w3p, w3p, l, cf1);
    cf = tail ? addc_1(w3p + l, w3p + l, tail, cf2) : cf2;
