#declare _Exit: Status i32

ret 0

expect_eq: Got i32, Want i32, Code i32 =>
    Got isnt Want -> _Exit Code =>

expect_tok: Tok addr jsmntok, Type i32, Start i32, End i32, Size i32, Code i32 =>
    expect_eq [Tok.Type], Type, Code =>
    expect_eq [Tok.Start], Start, Code =>
    expect_eq [Tok.End], End, Code =>
    expect_eq [Tok.Size], Size, Code =>
