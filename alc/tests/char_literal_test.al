#declare _Exit: Status i32
#declare strlen: S addr u8 => Len usize

[Js] :: 4*u8{.0 '[' .1 '1' .2 ',' .3 ']'} =[]
[Js.0] isnt 91 -> _Exit 1 =>
[Js.1] isnt 49 -> _Exit 2 =>
[Js.2] isnt 44 -> _Exit 3 =>
[Js.3] isnt 93 -> _Exit 4 =>

[Q] :: 3*u8{.0 '\'' .1 '"' .2 '\\'} =[]
[Q.0] isnt 39 -> _Exit 5 =>
[Q.1] isnt 34 -> _Exit 6 =>
[Q.2] isnt 92 -> _Exit 7 =>

C :: ':'
C isnt 58 -> _Exit 8 =>

L :: strlen "a\"b"=>
L isnt 3 -> _Exit 9 =>

ret 0
