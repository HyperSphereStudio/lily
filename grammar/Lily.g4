/* The grammar of Lily, from the whole program down to a single word.

   The compiler reads Lily with a parser written by hand in C, compiler/core/parse.c, because that one is fast, needs nothing else
   and can say what went wrong. This file says the same in a form that is easy to read. ANTLR makes a second parser of it, and
   compiler/tests/parity.py compares the two on thousands of programs. So what is written here is what Lily really is.

   Two things are decided before the grammar sees them, in layout.py: indentation becomes NL, INDENT and DEDENT, and inside
   ( ) and [ ] the end of a line means nothing. Only where a matrix is written, as in [1 2; 3 4], a space between two values
   becomes GAP and a new line becomes ROW.

   After a change:  make grammar  in compiler/ */
grammar Lily;
tokens { NL, INDENT, DEDENT, GAP, ROW }

program : (statement NL)* EOF ;

// ---- statements

statement
    : 'public'? 'use' postfix (',' postfix)*                                              # use            // public: only in a context
    | 'context' name ('on' name (',' name)*)? block?                                      # context
    | mark* (mutable='mutable'? kind='type' | kind=('concept' | 'claim')) postfix where* (value | block)?  # kindOfThing    // mutable: shared, and can change
    | mark* 'library' name suffix* where* (value | block)?                                # library
    | 'while' expression where* block                                                     # while
    | 'return' expression?                                                                # return
    | 'break'                                                                             # break
    | 'continue'                                                                          # continue
    | mark* changes='var'? name ':' expression where* value?                                      # typedName      // x: Int = 3
    | mark* head ('->' expression)? where* (value | block)?                               # meaning        // f(x) = ..., x = ..., f(x)
    | head change=('+=' | '-=' | '*=' | '/=' | '.=' | '.+=' | '.-=' | '.*=' | './=') (expression | NL INDENT expression NL DEDENT)  # change
    ;
mark  : 'public' | 'open' | 'extend' | 'proven' ;
where : 'where' condition (',' condition)* ;
condition : name ':' expression | expression ;
value : '=' (expression | NL INDENT expression NL DEDENT) ;
block : ':' (statement | NL INDENT (statement NL)+ DEDENT) ;          // one statement on the same line, or an indented block

// A definition looks like its use: f(x), (a: T) + (b: T), g[i: Int]. Whether it defines something or gives a name its value
// is told from what stands here: a call or a name with a type defines, and anything else is a name or a place.
head : (name | '(' arguments ')') '=>' expression | pipe ('catch' handler)* ;

// ---- expressions, from what binds least to what binds most

expression : head ('->' expression)? ;                                // the arrow is for types of functions, as in Int -> Bool
handler
    : ('return' expression? | 'break' | 'continue')                   // find(x) catch return 0
    | pattern? block                                                  // find(x) catch e: ...
    | pipe                                                            // find(x) catch 0
    ;
pattern    : NAME | name ('.' word)* '(' arguments ')' | '(' name ':' expression ')' ;
pipe       : logic ('|>' logic)* ;
logic      : comparison (('and' comparison)+ | ('or' comparison)+)? ; // never both without parentheses
comparison : 'not' comparison | range (compare range)* ;              // 0 <= x < 1 reads as in mathematics
compare    : '==' | '!=' | '<' | '<=' | '>' | '>=' | 'in' | '.==' | '.!=' | '.<' | '.<=' | '.>' | '.>=' ;
range      : sum (('..' | '..<') sum step?)? ;
step       : 'by' sum ;
sum        : product (('+' | '-' | '.+' | '.-') product)* ;
product    : unary (('*' | '/' | '%' | '\\' | '.*' | './' | '.%') unary)* ;    // a \ b is the x with a * x == b
unary      : ('-' | 'try' | 'var') unary | power | 'any' unary ;      // any Shape; but any(xs) is a call
power      : (quantity | postfix) (('^' | '.^') unary)? ;             // -x^2 is -(x^2), and x^-2 works
quantity   : NUMBER (NAME | '[' expression ']') ;                     // 3 m, 3[m / s]

postfix : primary suffix* ;
suffix
    : '(' arguments ')'                                               # call
    | '.' '(' arguments ')'                                           # each           // f.(xs): for every value
    | '[' (place (',' place)* ','?)? ']'                              # index
    | '.' word                                                        # field
    | '.' '$' name                                                    # splicedField
    | '?'                                                             # maybe
    | '\''                                                            # adjoint        // a'
    ;
arguments : (argument (',' argument)* ','?)? ;
argument  : name ':' expression | operator | expression ;
operator  : '+' | '-' | '*' | '/' | '%' | '^' | '.+' | '.-' | '.*' | './' | '.^' | '==' | '!=' | '<' | '<=' | '>' | '>='
          | 'and' | 'or' | 'not' | 'in' ;                             // fold(+, xs, 0)
place                                                                 // inside of xs[...] an end may be left out
    : open='..' sum? step?
    | open='..<' sum step?
    | sum open='..' step?
    | argument
    ;

primary
    : NUMBER                                                          # number
    | STRING                                                          # text
    | name                                                            # variable
    | '(' arguments ')'                                               # parentheses    // (a), (a, b)
    | '[' arguments ']'                                               # list
    | '[' rows (FURTHER rows)* FURTHER? ']'                                 # matrix         // [1 2; 3 4], and ;;; for a third dimension
    | 'if' expression block (NL? 'else' 'if' expression block)* (NL? 'else' block)?       # if
    | 'match' expression ':' (arm | NL INDENT (arm NL)+ DEDENT)       # match
    | 'parallel'? 'for' groups where* block                           # for
    | 'for' 'all' groups where* ':' (expression | NL INDENT (expression NL)+ DEDENT)      # forAll
    | 'try' block (NL? 'catch' expression? where* block)* (NL? 'finally' block)?          # try
    | 'with' name '=' expression (',' name '=' expression)* block     # with
    | 'in' 'context' name block                                       # inContext
    | 'context' '.' word                                              # contextFact
    | 'trusted' STRING block                                          # trusted
    | 'quote' ('(' expression ')' | block)                            # quote
    | '$' ('(' expression ')' | name)                                 # splice
    | '@' postfix                                                     # compileTime
    | '.' word                                                        # rowField
    | '...'                                                           # later
    ;
rows   : row ((';' | ROW) row)* ';'? ;
row    : expression (GAP expression)* ;
arm    : ('else' | expression where*) block ;
groups : group (',' group)* ;
// What follows `for all` is true or false, and no statement: for all i in 0..<n: xs[i] > 0
group  : target (',' name)* ('in' expression)? ;                      // i in 0..<3, or k, v in pairs
target : name | '(' arguments ')' ;

// Words that mean something in one place only, and are ordinary names everywhere else
name : NAME | 'by' | 'on' | 'any' | 'all' | 'with' | 'library' | 'parallel' | 'trusted' | 'mutable' | 'true' | 'false' ;
// After a dot every word is a name
word : name | 'type' | 'concept' | 'claim' | 'use' | 'where' | 'if' | 'else' | 'match' | 'for' | 'in' | 'while' | 'return' | 'break'
     | 'continue' | 'public' | 'open' | 'extend' | 'proven' | 'var' | 'try' | 'catch' | 'finally' | 'and' | 'or' | 'not'
     | 'quote' | 'context' ;

// ---- words

NUMBER  : '0x' [0-9a-fA-F_]+ | '0b' [01_]+ | DIGITS ('.' [0-9]+)? ([eE] [+-]? [0-9]+)? ;
STRING  : '"' (ESCAPE | HOLE | ~["\\\n\r{])* '"'                      // "{x}" puts x in, and may hold more text: "{f("a")}"
        | '"' (ESCAPE | ~["\\\n\r])* '"' ;
NAME    : [\p{L}\p{Nl}_] [\p{L}\p{N}\p{M}\p{Pc}]* ;
SPACE   : [ \t\r\n]+ -> skip ;
FURTHER : ';;' ';'* ;
COMMENT : '#' ~[\n]* -> skip ;
fragment DIGITS : [0-9] [0-9_]* ;
fragment ESCAPE : '\\' ~[\n\r] ;
fragment HOLE   : '{' (STRING | HOLE | ~["{}\n\r])* '}' ;
