#declare _Exit: Status i32

[Buf] :: 3*u8{.0 'a' .1 0 .2 'c'} =[]
A :: at Buf.., 0 =>
A isnt 'a' -> _Exit 1 =>
B :: at Buf.., 1 =>
B isnt 0 -> _Exit 2 =>
C :: at Buf.., 7 =>
C isnt 0 -> _Exit 3 =>
D :: at Buf.., 2 =>
D isnt 'c' -> _Exit 4 =>

ret 0

at: S slice !u8, I u32 => u8
    C :: [S * I ! ret 0] ! ret 0
    ret C
