#declare _Exit: Status i32

R :: big =>
Want :: u64{0x100000000}
R isnt Want -> _Exit 1 =>
S :: small =>
S isnt 255 -> _Exit 2 =>
ret 0

big: => u64
    ret 0x100000000

small: => u8
    ret 255
