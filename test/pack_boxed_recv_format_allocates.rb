# spinel: gc-stress
# The receiver Array#pack makes stays rooted while a format that
# allocates is built, whichever order the C compiler runs the operands in.
p ([]; []).pack(("x".dup; "U*"))
p ([]; [65, 66]).pack(("x".dup; "U*"))
p ("x".dup; [1, 2]).pack(("y".dup; "C*"))
