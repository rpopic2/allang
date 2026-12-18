#declare _Exit: Status i32

[A] :: 2*u8{.0 1 .1 2} =[]
[B] :: 2*u8{.0 3 .1 4} =[]
R :: nested 10, A.., B.. =>
R isnt 13 -> _Exit 1 =>
R2 :: nested 0, A.., B.. =>
R2 isnt 3 -> _Exit 2 =>

ret 0

nested: N u32, S slice u8, T slice u8 => u32
    loop:
        X :: N + 1
        X > 5 ->
            Y :: X + 1
            Y > 5 ->
                loop.break->
        loop.break->
    loop.break:
    P :: N + 1
    Q :: P + 2
    ret Q
