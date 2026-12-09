# A plain String literal is frozen with no comment at the top of the file,
# as in the code that spinel compiles. One text has one String: a literal
# answers the same object at each run, and so do two literals of the same
# text. CRuby runs this file with --enable-frozen-string-literal.

s = "abc"
p s.frozen?, (begin; s << "d"; rescue => e; e.class; end), s
def lit = "in method"
p lit.equal?(lit), "abc".equal?(s), "abc".equal?("abd")
p "".frozen?, "".equal?("")

# adjacent literals are one literal, and __FILE__ is one too
p ("a" "b").frozen?, ("a" "b").equal?("ab"), __FILE__.frozen?
p ?a.frozen?, %q(x).frozen?, %w[a b].first.frozen?
h = <<~T
  doc
T
p h.frozen?

# a String that the program makes is mutable
x = 1
p "a#{x}".frozen?, String.new("z").frozen?, "q".dup.frozen?, (+"m").frozen?
t = +"abc"
t << "d"
p t, s

# a literal with a `#{}` is mutable, also when the `#{}` holds a plain
# literal
p "#{'abc'}".frozen?, "#{'x'}#{'y'}".frozen?, "p#{"q" "r"}".frozen?
w = "#{'abc'}"
w << "d"
p w

# String#-@ answers the String of the literal
p (-("ab" + "c")).equal?(s), (-s).equal?(s)

# the String of a literal takes no singleton class
p (begin; def s.foo = 1; rescue TypeError => e; e.message; end)
p (begin; class << "abc"; end; rescue TypeError => e; e.message; end)
p (begin; "abc".singleton_class; rescue TypeError => e; e.message; end)
p (begin; "abc".instance_variable_set(:@a, 1); rescue => e; e.class; end)
u = String.new("abc")
def u.foo = 2
p u.foo, "abc".respond_to?(:foo)

# the String of `-s` is the object of each literal of its text, also
# before a literal of that text runs
i = -(String.new("in") + String.new("terned"))
p (begin; def i.foo = 1; rescue TypeError => e; e.message; end)
p (begin; class << "interned"; end; rescue TypeError => e; e.message; end)
p "interned".respond_to?(:foo), i.equal?("interned")

# a literal of eval is frozen too, and is the String of the same text
p eval('"abc"').equal?(s), eval('"only in eval"').frozen?
