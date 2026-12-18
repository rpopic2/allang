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
case_11 =>
case_12 =>

ret 0

case_1: =>
    [Js] :: 2*u8{.0 '{' .1 '}'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 1, 10 =>
    expect_tok Toks.0, 1, 0, 2, 0, 11 =>

case_2: =>
    [Js] :: 2*u8{.0 '[' .1 ']'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 1, 20 =>
    expect_tok Toks.0, 2, 0, 2, 0, 21 =>

case_3: =>
    [Js] :: 7*u8{.0 '{' .1 '"' .2 'a' .3 '"' .4 ':' .5 '0' .6 '}'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 3, 30 =>
    expect_tok Toks.0, 1, 0, 7, 1, 31 =>
    expect_tok Toks.1, 4, 2, 3, 1, 32 =>
    expect_tok Toks.2, 8, 5, 6, 0, 33 =>

case_4: =>
    [Js] :: 11*u8{.0 '[' .1 '1' .2 '0' .3 ',' .4 '"' .5 'a' .6 '"' .7 ',' .8 '{' .9 '}' .10 ']'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 4, 40 =>
    expect_tok Toks.0, 2, 0, 11, 3, 41 =>
    expect_tok Toks.1, 8, 1, 3, 0, 42 =>
    expect_tok Toks.2, 4, 5, 6, 0, 43 =>
    expect_tok Toks.3, 1, 8, 10, 0, 44 =>

case_5: =>
    [Js] :: 17*u8{.0 '{' .1 '"' .2 'a' .3 '"' .4 ':' .5 '{' .6 '"' .7 'b' .8 '"' .9 ':' .10 '[' .11 '1' .12 ',' .13 '2' .14 ']' .15 '}' .16 '}'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 7, 50 =>
    expect_tok Toks.0, 1, 0, 17, 1, 51 =>
    expect_tok Toks.1, 4, 2, 3, 1, 52 =>
    expect_tok Toks.2, 1, 5, 16, 1, 53 =>
    expect_tok Toks.3, 4, 7, 8, 1, 54 =>
    expect_tok Toks.4, 2, 10, 15, 2, 55 =>
    expect_tok Toks.5, 8, 11, 12, 0, 56 =>
    expect_tok Toks.6, 8, 13, 14, 0, 57 =>

case_6: =>
    [Js] :: 13*u8{.0 '{' .1 '"' .2 'a' .3 '"' .4 ':' .5 '1' .6 ',' .7 '"' .8 'b' .9 '"' .10 ':' .11 '2' .12 '}'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 5, 60 =>
    expect_tok Toks.0, 1, 0, 13, 2, 61 =>
    expect_tok Toks.1, 4, 2, 3, 1, 62 =>
    expect_tok Toks.2, 8, 5, 6, 0, 63 =>
    expect_tok Toks.3, 4, 8, 9, 1, 64 =>
    expect_tok Toks.4, 8, 11, 12, 0, 65 =>

case_7: =>
    [Js] :: 39*u8{.0 '{' .1 ' ' .2 '"' .3 'a' .4 '"' .5 ' ' .6 ':' .7 ' ' .8 't' .9 'r' .10 'u' .11 'e' .12 ',' .13 ' ' .14 '"' .15 'b' .16 '"' .17 ' ' .18 ':' .19 ' ' .20 '[' .21 ' ' .22 'n' .23 'u' .24 'l' .25 'l' .26 ' ' .27 ',' .28 ' ' .29 '-' .30 '1' .31 '.' .32 '5' .33 'e' .34 '3' .35 ' ' .36 ']' .37 ' ' .38 '}'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 7, 70 =>
    expect_tok Toks.0, 1, 0, 39, 2, 71 =>
    expect_tok Toks.1, 4, 3, 4, 1, 72 =>
    expect_tok Toks.2, 8, 8, 12, 0, 73 =>
    expect_tok Toks.3, 4, 15, 16, 1, 74 =>
    expect_tok Toks.4, 2, 20, 37, 2, 75 =>
    expect_tok Toks.5, 8, 22, 26, 0, 76 =>
    expect_tok Toks.6, 8, 29, 35, 0, 77 =>

case_8: =>
    [Js] :: 13*u8{.0 '[' .1 '[' .2 '1' .3 ']' .4 ',' .5 '[' .6 '2' .7 ',' .8 '[' .9 '3' .10 ']' .11 ']' .12 ']'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 7, 80 =>
    expect_tok Toks.0, 2, 0, 13, 2, 81 =>
    expect_tok Toks.1, 2, 1, 4, 1, 82 =>
    expect_tok Toks.2, 8, 2, 3, 0, 83 =>
    expect_tok Toks.3, 2, 5, 12, 2, 84 =>
    expect_tok Toks.4, 8, 6, 7, 0, 85 =>
    expect_tok Toks.5, 2, 8, 11, 1, 86 =>
    expect_tok Toks.6, 8, 9, 10, 0, 87 =>

case_9: =>
    [Js] :: 4*u8{.0 't' .1 'r' .2 'u' .3 'e'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 1, 90 =>
    expect_tok Toks.0, 8, 0, 4, 0, 91 =>

case_10: =>
    [Js] :: 7*u8{.0 '{' .1 '"' .2 'a' .3 '"' .4 ':' .5 '1' .6 '}'} =[]
    [Toks] :: 3*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 3, 100 =>
    expect_tok Toks.0, 1, 0, 7, 1, 101 =>
    expect_tok Toks.1, 4, 2, 3, 1, 102 =>
    expect_tok Toks.2, 8, 5, 6, 0, 103 =>

case_11: =>
    [Js] :: 8*u8{.0 '[' .1 '1' .2 ']' .3 0 .4 0 .5 '[' .6 '2' .7 ']'} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 2, 110 =>
    expect_tok Toks.0, 2, 0, 3, 1, 111 =>
    expect_tok Toks.1, 8, 1, 2, 0, 112 =>

case_12: =>
    [Js] :: 8*u8{.0 9 .1 '[' .2 13 .3 10 .4 '1' .5 ' ' .6 ']' .7 10} =[]
    [Toks] :: 10*jsmntok{.. 0} =[]
    [Parser] :: jsmn_parser{.. 0} =[]
    jsmn_init Parser =>
    R :: jsmn_parse Parser, Js.., Toks.. =>
    expect_eq R, 2, 120 =>
    expect_tok Toks.0, 2, 1, 7, 1, 121 =>
    expect_tok Toks.1, 8, 4, 5, 0, 122 =>
