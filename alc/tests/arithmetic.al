#compile_all expect.al

same_sign_widen =>
signed_dominant_add =>
sub_narrow_rhs =>
sub_narrow_lhs =>
signed_extend_negative =>
cmp_narrow_rhs =>
cmp_narrow_lhs =>
narrow_cast =>

ret 0

same_sign_widen: =>
    A :: u32{5}
    B :: u64{10}
    Wide :: u64{A}
    Sum :: Wide + B
    expect Sum is 15 =>

signed_dominant_add: =>
    A :: i64{100}
    B :: u32{7}
    Wide :: i64{B}
    Sum :: A + Wide
    expect Sum is 107 =>

sub_narrow_rhs: =>
    A :: u64{50}
    B :: u32{20}
    Wide :: u64{B}
    Diff :: A - Wide
    expect Diff is 30 =>

sub_narrow_lhs: =>
    A :: u32{50}
    B :: u64{20}
    Wide :: u64{A}
    Diff :: Wide - B
    expect Diff is 30 =>

signed_extend_negative: =>
    A :: i64{100}
    Small :: i32{10}
    Big :: i32{30}
    B :: Small - Big
    Wide :: i64{B}
    Sum :: A + Wide
    expect Sum is 80 =>

cmp_narrow_rhs: =>
    A :: i64{100}
    B :: u32{50}
    Wide :: i64{B}
    A > Wide ->
        ret
    _Exit 81 =>

cmp_narrow_lhs: =>
    A :: u32{50}
    B :: i64{100}
    Wide :: i64{A}
    Wide < B ->
        ret
    _Exit 82 =>

narrow_cast: =>
    A :: u32{0x1234}
    Low :: u8{A}
    Low isnt 0x34 ->
        _Exit 83 =>
    ret
