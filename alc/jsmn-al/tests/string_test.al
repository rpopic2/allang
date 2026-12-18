#compile_all ../jsmn.al
#compile_all ../test_util.al

case_1 =>
case_2 =>
case_3 =>
case_4 =>
case_5 =>
case_6 =>
case_7 =>
case_8 =>
case_9 =>
case_10 =>

ret 0

case_1: =>
    [Js] :: 6*u8{.0 '"' .1 'a' .2 92 .3 '"' .4 'b' .5 '"'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 1, 10 =>
    expect_tok Toks.0, 4, 1, 5, 0, 11 =>

case_2: =>
    [Js] :: 10*u8{.0 '"' .1 92 .2 'u' .3 '0' .4 '0' .5 'e' .6 '9' .7 92 .8 'n' .9 '"'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 1, 20 =>
    expect_tok Toks.0, 4, 1, 9, 0, 21 =>

case_3: =>
    [Js] :: 11*u8{.0 '[' .1 '"' .2 92 .3 92 .4 '"' .5 ',' .6 '"' .7 92 .8 '/' .9 '"' .10 ']'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 3, 30 =>
    expect_tok Toks.0, 2, 0, 11, 2, 31 =>
    expect_tok Toks.1, 4, 2, 4, 0, 32 =>
    expect_tok Toks.2, 4, 7, 9, 0, 33 =>

case_4: =>
    [Js] :: 21*u8{.0 '{' .1 '"' .2 'k' .3 92 .4 't' .5 'e' .6 'y' .7 '"' .8 ':' .9 '"' .10 'v' .11 92 .12 'b' .13 'a' .14 'l' .15 92 .16 'f' .17 92 .18 'r' .19 '"' .20 '}'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 3, 40 =>
    expect_tok Toks.0, 1, 0, 21, 1, 41 =>
    expect_tok Toks.1, 4, 2, 7, 1, 42 =>
    expect_tok Toks.2, 4, 10, 19, 0, 43 =>

case_5: =>
    [Js] :: 4*u8{.0 '"' .1 92 .2 'x' .3 '"'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -2, 50 =>

case_6: =>
    [Js] :: 8*u8{.0 '"' .1 92 .2 'u' .3 '0' .4 '0' .5 'g' .6 '0' .7 '"'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -2, 60 =>

case_7: =>
    [Js] :: 6*u8{.0 '"' .1 92 .2 'u' .3 '1' .4 '2' .5 '"'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -2, 70 =>

case_8: =>
    [Js] :: 4*u8{.0 '"' .1 'a' .2 'b' .3 'c'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -3, 80 =>

case_9: =>
    [Js] :: 2*u8{.0 '"' .1 92} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -3, 90 =>

case_10: =>
    [Js] :: 6*u8{.0 '"' .1 'a' .2 92 .3 'u' .4 '1' .5 '2'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -3, 100 =>
