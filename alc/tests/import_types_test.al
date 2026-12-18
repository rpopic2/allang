#compile_all import_types_lib.al
#declare _Exit: Status i32

[P] :: lib_pair{.A 3 .B 4} =[]
S :: lib_sum P =>
S isnt LIB_SEVEN -> _Exit 1 =>
B :: lib_get_b P =>
B isnt 4 -> _Exit 2 =>

ret 0

lib_get_b: P addr lib_pair => i32
    B :: [P.B]
    ret B
