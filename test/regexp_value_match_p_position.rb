# Regexp#match? with a position on a Regexp that a method call or a
# parenthesized expression answers.
def f = /x/
p f.match?("xy", 0)
p f.match?("xy", 1)
p((1; /x/).match?("xy", 0))
r = /y/
p((1; r).match?("xy", 1))
p((1; r).match?("xy", 2))
p f.match?("ax", -1)
