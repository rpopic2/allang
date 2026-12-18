LIB_SEVEN: 7

ret 0

lib_pair:
    struct { A u32, B i32 }

lib_sum: P addr lib_pair => i32
    A :: [P.A]
    B :: [P.B]
    C :: i32{A}
    ret C + B
