# The keyword_init form of a Struct.new member name only the run time
# knows: refused at compile time rather than rejecting the keyword at run
# time as an unknown member.
m = ARGV.empty? ? :x : ARGV[0].to_sym
K = Struct.new(:a, m, keyword_init: true)
p K.new(a: 1, x: 2)
