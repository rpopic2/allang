#declare _Exit: Status i32

A :: 10
B :: 20
C :: 30
R :: inner_scope 5 =>
R isnt 7 -> _Exit 1 =>
A isnt 10 -> _Exit 2 =>
B isnt 20 -> _Exit 3 =>
C isnt 30 -> _Exit 4 =>

ret 0

inner_scope: X i32 => i32
    X > 0 ->
        Y :: X + 1
        Z :: Y + 1
        ret Z
    ret X
