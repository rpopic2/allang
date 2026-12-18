#declare _Exit: Status i32

add_big =>
sub_big =>
cmp_big =>
chain_big =>
add_u32max =>
sub_i32min =>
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
