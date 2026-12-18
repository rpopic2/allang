#declare _Exit: Status i32

[A] :: 2*u8{.0 1 .1 2} =[]
[A.0] isnt 1 -> _Exit 1 =>
[A.1] isnt 2 -> _Exit 2 =>

[B] :: 2*u8{.0 3 .1 200} =[]
[B.0] isnt 3 -> _Exit 3 =>
[B.1] isnt 200 -> _Exit 4 =>

ret 0
