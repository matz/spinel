# spinel: gc-stress
# The separator String#split makes stays rooted while a limit that
# allocates is built, whichever order the C compiler runs the operands in.
r = []
"a\xffb\xffc".b.split("\xff".b, (Object.new; 2)) { |s| r << s }
p r
p "a,b,c".split(",".dup, ("x".dup; 2))
p "a-b-c".split(("x".dup; "-".dup), (Object.new; -1))
