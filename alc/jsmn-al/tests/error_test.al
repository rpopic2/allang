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

ret 0

case_1: =>
    [Js] :: 6*u8{.0 '{' .1 '"' .2 'a' .3 '"' .4 ':' .5 '1'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -3, 10 =>

case_2: =>
    [Js] :: 3*u8{.0 '[' .1 '1' .2 '}'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -2, 20 =>

case_3: =>
    [Js] :: 1*u8{.0 ']'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -2, 30 =>

case_4: =>
    [Js] :: 10*u8{.0 '{' .1 '"' .2 'a' .3 '"' .4 ':' .5 '[' .6 '1' .7 ',' .8 '2' .9 '}'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -2, 40 =>

case_5: =>
    [Js] :: 5*u8{.0 '[' .1 '1' .2 ',' .3 '2' .4 ']'} =[]
    [Toks] :: 2*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -1, 50 =>

case_6: =>
    [Js] :: 9*u8{.0 '{' .1 '"' .2 'a' .3 '"' .4 ':' .5 '"' .6 'b' .7 '"' .8 '}'} =[]
    [Toks] :: 2*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -1, 60 =>

case_7: =>
    [Js] :: 4*u8{.0 '[' .1 '1' .2 1 .3 ']'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -2, 70 =>

case_8: =>
    [Js] :: 4*u8{.0 '[' .1 '1' .2 127 .3 ']'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -2, 80 =>

case_9: =>
    [Js] :: 4*u8{.0 '[' .1 't' .2 'r' .3 'u'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, -3, 90 =>
