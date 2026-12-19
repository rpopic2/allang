#declare _Exit: Status i32

add_big =>
sub_big =>
cmp_big =>
chain_big =>
add_u32max =>
sub_i32min =>
R :: ret_big =>
Want :: u64{0x123456789}
R isnt Want -> _Exit 11 =>
arg_big 0x123456789 =>
add_mid =>
neg_wide =>
ret 0

add_big: =>
    A :: u64{5}
    Big :: A + 0x100000000
    Want :: u64{0x100000005}
    Big isnt Want -> _Exit 1 =>

sub_big: =>
    A :: u64{0x100000005}
    Back :: A - 0x100000000
    Back isnt 5 -> _Exit 2 =>

cmp_big: =>
    A :: u64{0x100000005}
    A isnt 0x100000005 -> _Exit 3 =>
    A < 0x100000006 ->
        ret
    _Exit 4 =>

chain_big: =>
    A :: u64{5}
    Chain :: A + 1 + 0x123456789abcdef
    Chain isnt 0x123456789abcdf5 -> _Exit 5 =>

add_u32max: =>
    A :: u64{5}
    Max :: A + 0xffffffff
    Max isnt 0x100000004 -> _Exit 6 =>

sub_i32min: =>
    A :: i64{-5}
    Low :: A - 0x80000000
    Low isnt -2147483653 -> _Exit 7 =>

ret_big: => u64
    ret 0x123456789

arg_big: N u64 =>
    Want :: u64{0x123456789}
    N isnt Want -> _Exit 8 =>

add_mid: =>
    A :: u64{5}
    Mid :: A + 4097
    Mid isnt 4102 -> _Exit 9 =>

neg_wide: =>
    A :: i64{-0x12345678}
    B :: i64{0}
    C :: B - 0x12345678
    A isnt C -> _Exit 10 =>
