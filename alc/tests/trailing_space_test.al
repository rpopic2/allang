#declare _Exit: Status i32 

R :: f 97 =>  
R isnt 1 -> _Exit 1 =>
[A] :: 2*u8{.0 1 .1 2} =[] 
X :: [A.1]   
X isnt 2 -> _Exit 2 =>
C :: 'a' 
C isnt 97 -> _Exit 3 =>
ret 0

f: A u8 => i32 
    A is 97 -> 
        ret 1
    ret 0
