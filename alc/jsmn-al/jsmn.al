// port jsmn to al
// 
// MIT License
//
// Copyright (c) 2010 Serge Zaitsev
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
// 

JSMN_UNDEFINED: 0
JSMN_OBJECT: 1
JSMN_ARRAY: 2
JSMN_STRING: 4
JSMN_PRIMITIVE: 8

JSMN_ERROR_NOMEM: -1
JSMN_ERROR_INVAL: -2
JSMN_ERROR_PART: -3

ret 0

jsmn_parser:
    struct {
        Pos u32,
        Toknext u32,
        Toksuper i32,
    }

jsmntok:
    struct {
        Type i32,
        Start i32,
        End i32,
        Size i32,
    }

jsmn_init: Parser addr jsmn_parser =>
    0 =[Parser.Pos]
    0 =[Parser.Toknext]
    -1 =[Parser.Toksuper]

jsmn_pos: Parser addr jsmn_parser => i32
    Pos :: [Parser.Pos]
    ret i32{Pos}

jsmn_last: Parser addr jsmn_parser => i32
    Toknext :: [Parser.Toknext]
    Last :: i32{Toknext}
    ret Last - 1

jsmn_cur: Parser addr jsmn_parser, Js slice !u8 => u8
    Pos :: [Parser.Pos]
    C :: [Js * Pos ! ret 0] ! ret 0
    ret C

jsmn_alloc_token: Parser addr jsmn_parser, Tokens slice jsmntok => !addr jsmntok
    Toknext :: [Parser.Toknext]
    Tok :: Tokens * Toknext ! eret
    Toknext + 1 =[Parser.Toknext]
    -1 =[Tok.Start]
    -1 =[Tok.End]
    0 =[Tok.Size]
    ret Tok

jsmn_fill_token: Token addr jsmntok, Type i32, StartPos u32, EndPos u32 =>
    Type =[Token.Type]
    Start :: i32{StartPos}
    Start =[Token.Start]
    End :: i32{EndPos}
    End =[Token.End]
    0 =[Token.Size]

jsmn_inc_super_size: Parser addr jsmn_parser, Tokens slice jsmntok =>
    Toksuper :: [Parser.Toksuper]
    Toksuper is -1 -> ret
    Tmp :: Tokens * Toksuper ! ret
    [Tmp.Size] + 1 =[Tmp.Size]

jsmn_parse_primitive: Parser addr jsmn_parser, Js slice !u8, Tokens slice jsmntok => i32
    [Start] :: [Parser.Pos] =[]

    loop:
        C :: jsmn_cur Parser, Js =>
        C is 0 found->
        C is ':' found->
        C is '\t' found->
        C is '\r' found->
        C is '\n' found->
        C is ' ' found->
        C is ',' found->
        C is ']' found->
        C is '}' found->
        C < 32 invalid->
        C >= 127 invalid->
        [Parser.Pos] + 1 =[Parser.Pos]
        loop->

    invalid:
    [Start] =[Parser.Pos]
    ret JSMN_ERROR_INVAL

    found:
    Tokens.Length is 0 ->
        [Parser.Pos] - 1 =[Parser.Pos]
        ret 0
    Token :: jsmn_alloc_token Parser, Tokens =>
    Token ! nomem->
    jsmn_fill_token Token, JSMN_PRIMITIVE, [Start], [Parser.Pos] =>
    [Parser.Pos] - 1 =[Parser.Pos]
    ret 0

    nomem:
    [Start] =[Parser.Pos]
    ret JSMN_ERROR_NOMEM

jsmn_parse_escape: Parser addr jsmn_parser, Js slice !u8 => i32
    Pos :: [Parser.Pos] + 1
    D :: [Js * Pos ! ret 0] ! ret JSMN_ERROR_INVAL
    Pos =[Parser.Pos]
    D is '"' -> ret 0
    D is '/' -> ret 0
    D is '\\' -> ret 0
    D is 'b' -> ret 0
    D is 'f' -> ret 0
    D is 'r' -> ret 0
    D is 'n' -> ret 0
    D is 't' -> ret 0
    D isnt 'u' -> ret JSMN_ERROR_INVAL

    Pos + 1 =[Parser.Pos]
    [I] :: i32{0} =[]
    hex:
        [I] >= 4 hex.break->
        E :: jsmn_cur Parser, Js =>
        E is 0 hex.break->
        E < '0' -> ret JSMN_ERROR_INVAL
        E <= '9' hex.next->
        E < 'A' -> ret JSMN_ERROR_INVAL
        E <= 'F' hex.next->
        E < 'a' -> ret JSMN_ERROR_INVAL
        E > 'f' -> ret JSMN_ERROR_INVAL
        hex.next->
    hex.next:
    [I] + 1 =[I]
    [Parser.Pos] + 1 =[Parser.Pos]
    hex->
    hex.break:

    [Parser.Pos] - 1 =[Parser.Pos]
    ret 0

jsmn_parse_string: Parser addr jsmn_parser, Js slice !u8, Tokens slice jsmntok => i32
    [Start] :: [Parser.Pos] =[]
    [Start] + 1 =[Parser.Pos]

    loop:
        C :: jsmn_cur Parser, Js =>
        C is 0 loop.break->
        C is '"' ->
            Tokens.Length is 0 -> ret 0
            Token :: jsmn_alloc_token Parser, Tokens =>
            Token ! nomem->
            jsmn_fill_token Token, JSMN_STRING, [Start] + 1, [Parser.Pos] =>
            ret 0
        C is '\\' ->
            R :: jsmn_parse_escape Parser, Js =>
            R < 0 ->
                [Start] =[Parser.Pos]
                ret R
        [Parser.Pos] + 1 =[Parser.Pos]
        loop->
    loop.break:

    [Start] =[Parser.Pos]
    ret JSMN_ERROR_PART

    nomem:
    [Start] =[Parser.Pos]
    ret JSMN_ERROR_NOMEM

jsmn_open: Parser addr jsmn_parser, Tokens slice jsmntok, Type i32 => i32
    Token :: jsmn_alloc_token Parser, Tokens =>
    Token ! ret JSMN_ERROR_NOMEM
    jsmn_inc_super_size Parser, Tokens =>
    Type =[Token.Type]
    Pos :: jsmn_pos Parser =>
    Pos =[Token.Start]
    Last :: jsmn_last Parser =>
    Last =[Parser.Toksuper]
    ret 0

jsmn_close: Parser addr jsmn_parser, Tokens slice jsmntok, Type i32 => i32
    [Idx] :: jsmn_last Parser => =[]

    find:
        I :: [Idx]
        I < 0 -> ret JSMN_ERROR_INVAL
        Token :: Tokens * I ! ret JSMN_ERROR_INVAL
        [Token.Start] isnt -1 ->
            [Token.End] is -1 ->
                [Token.Type] isnt Type -> ret JSMN_ERROR_INVAL
                -1 =[Parser.Toksuper]
                Pos :: jsmn_pos Parser =>
                Pos + 1 =[Token.End]
                find.break->
        I - 1 =[Idx]
        find->
    find.break:

    super:
        I :: [Idx]
        I < 0 super.break->
        Token :: Tokens * I ! super.break->
        [Token.Start] isnt -1 ->
            [Token.End] is -1 ->
                I =[Parser.Toksuper]
                super.break->
        I - 1 =[Idx]
        super->
    super.break:
    ret 0

jsmn_comma: Parser addr jsmn_parser, Tokens slice jsmntok =>
    Toksuper :: [Parser.Toksuper]
    Toksuper is -1 -> ret
    Tmp :: Tokens * Toksuper ! ret
    [Tmp.Type] is JSMN_ARRAY -> ret
    [Tmp.Type] is JSMN_OBJECT -> ret

    [Idx] :: jsmn_last Parser => =[]
    find:
        I :: [Idx]
        I < 0 -> ret
        Tmp :: Tokens * I ! ret
        [Tmp.Start] isnt -1 ->
            [Tmp.End] is -1 ->
                [Tmp.Type] is JSMN_ARRAY ->
                    I =[Parser.Toksuper]
                    ret
                [Tmp.Type] is JSMN_OBJECT ->
                    I =[Parser.Toksuper]
                    ret
        I - 1 =[Idx]
        find->

jsmn_check_unclosed: Parser addr jsmn_parser, Tokens slice jsmntok => i32
    [Idx] :: jsmn_last Parser => =[]
    loop:
        I :: [Idx]
        I < 0 loop.break->
        Ptr :: Tokens * I ! loop.break->
        [Ptr.Start] isnt -1 ->
            [Ptr.End] is -1 -> ret JSMN_ERROR_PART
        I - 1 =[Idx]
        loop->
    loop.break:
    ret 0

jsmn_parse: Parser addr jsmn_parser, Js slice !u8, Tokens slice jsmntok => i32
    [Count] :: jsmn_last Parser => =[]
    [Count] + 1 =[Count]

    loop:
        C :: jsmn_cur Parser, Js =>
        C is 0 loop.break->
        C is '{' ->
            [Count] + 1 =[Count]
            Tokens.Length is 0 next->
            R :: jsmn_open Parser, Tokens, JSMN_OBJECT =>
            R < 0 -> ret R
            next->
        C is '[' ->
            [Count] + 1 =[Count]
            Tokens.Length is 0 next->
            R :: jsmn_open Parser, Tokens, JSMN_ARRAY =>
            R < 0 -> ret R
            next->
        C is '}' ->
            Tokens.Length is 0 next->
            R :: jsmn_close Parser, Tokens, JSMN_OBJECT =>
            R < 0 -> ret R
            next->
        C is ']' ->
            Tokens.Length is 0 next->
            R :: jsmn_close Parser, Tokens, JSMN_ARRAY =>
            R < 0 -> ret R
            next->
        C is '"' ->
            R :: jsmn_parse_string Parser, Js, Tokens =>
            R < 0 -> ret R
            [Count] + 1 =[Count]
            jsmn_inc_super_size Parser, Tokens =>
            next->
        C is '\t' next->
        C is '\r' next->
        C is '\n' next->
        C is ' ' next->
        C is ':' ->
            Last :: jsmn_last Parser =>
            Last =[Parser.Toksuper]
            next->
        C is ',' ->
            jsmn_comma Parser, Tokens =>
            next->
        R :: jsmn_parse_primitive Parser, Js, Tokens =>
        R < 0 -> ret R
        [Count] + 1 =[Count]
        jsmn_inc_super_size Parser, Tokens =>
        next->
    next:
    [Parser.Pos] + 1 =[Parser.Pos]
    loop->
    loop.break:

    Tokens.Length isnt 0 ->
        R :: jsmn_check_unclosed Parser, Tokens =>
        R < 0 -> ret R
    ret [Count]
