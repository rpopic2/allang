#compile_all ../jsmn.al
#compile_all ../test_util.al

case_1 =>
case_2 =>
case_3 =>
case_4 =>
case_5 =>

ret 0

case_1: =>
    [Js] :: 15*u8{.0 '[' .1 '1' .2 ',' .3 '2' .4 ',' .5 '{' .6 '"' .7 'a' .8 '"' .9 ':' .10 '"' .11 'b' .12 '"' .13 '}' .14 ']'} =[]
    [Toks] :: 1*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks..0 =>
    expect_eq R, 6, 10 =>

case_2: =>
    [Js] :: 9*u8{.0 '{' .1 '"' .2 'a' .3 '"' .4 ':' .5 '[' .6 '1' .7 ',' .8 '2'} =[]
    [Toks] :: 1*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks..0 =>
    expect_eq R, 5, 20 =>

case_3: =>
    [Js] :: 5*u8{.0 '"' .1 'a' .2 'b' .3 'c' .4 '"'} =[]
    [Toks] :: 1*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks..0 =>
    expect_eq R, 1, 30 =>

case_4: =>
    [Js] :: 4*u8{.0 '"' .1 'a' .2 'b' .3 'c'} =[]
    [Toks] :: 1*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks..0 =>
    expect_eq R, -3, 40 =>

case_5: =>
    [Js] :: 3*u8{.0 '[' .1 '1' .2 '}'} =[]
    [Toks] :: 1*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks..0 =>
    expect_eq R, 2, 50 =>
