#declare _Exit: Status i32

R :: add_one 41 =>
R isnt 42 -> _Exit 1 =>

ret 0

add_one: N u32 => u32
    P :: N + 1
    ret P
