#declare _Exit: Status i32

tk:
    struct { A i32, B i32, C i32, D i32 }

[Before] :: i32{11} =[]
[T] :: 3*tk{.. 0} =[]
[After] :: i32{22} =[]
E :: T.2
[E.D] isnt 0 -> _Exit 1 =>
[Before] isnt 11 -> _Exit 2 =>
[After] isnt 22 -> _Exit 3 =>

ret 0
