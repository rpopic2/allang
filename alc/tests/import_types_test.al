#compile_all import_types_lib.al
#declare _Exit: Status i32

[P] :: lib_pair{.A 3 .B 4} =[]
S :: lib_sum P =>
S isnt LIB_SEVEN -> _Exit 1 =>

ret 0
