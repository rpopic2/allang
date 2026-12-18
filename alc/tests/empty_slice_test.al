#declare _Exit: Status i32

[Arr] :: 3*i32{.. 0} =[]
L0 :: len Arr..0 =>
L0 isnt 0 -> _Exit 1 =>
L2 :: len Arr..2 =>
L2 isnt 2 -> _Exit 2 =>
L3 :: len Arr.. =>
L3 isnt 3 -> _Exit 3 =>

ret 0

len: S slice i32 => i32
    L :: S.Length
    ret i32{L}
