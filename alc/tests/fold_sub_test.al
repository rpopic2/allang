#declare _Exit: Status i32

A :: 10 - 3
A isnt 7 -> _Exit 1 =>
B :: u8{5 - 1}
B isnt 4 -> _Exit 2 =>
C :: 2 - 5 + 10
C isnt 7 -> _Exit 3 =>
R :: f 9 - 4 =>
R isnt 5 -> _Exit 4 =>
ret 0

f: N u32 => u32
    ret N
