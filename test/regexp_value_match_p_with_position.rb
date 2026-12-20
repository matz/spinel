# Regexp#match? with a start position on a Regexp that a method call or
# a parenthesized expression gives.
def f = /x/
p f.match?("xy", 0)
p f.match?("xy", 1)
p f.match?("axy", -2)
p f.match?(nil, 0) rescue p $!
p((1; /x/).match?("xy", 0))
r = /x/
p((1; r).match?("xy", 1))
p((1; r).match?("yx", 1))
"zz" =~ /z/
p f.match?("xy", 0)
p $~[0]
def g(s) = Regexp.new(s)
p g("b+").match?("abb", 1)
p g("b+").match?("abb", 3)
