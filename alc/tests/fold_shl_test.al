#declare _Exit: Status i32

A :: 1 shl 4
A isnt 16 -> _Exit 1 =>
B :: u8{3 shl 2 + 1}
B isnt 13 -> _Exit 2 =>
C :: f 1 shl 7 =>
C isnt 128 -> _Exit 3 =>
ret 0

f: N u8 => u8
    ret N
