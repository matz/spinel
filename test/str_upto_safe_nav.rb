# `s&.upto(t) { }`: a String s walks and answers s, a nil s answers nil
# and runs neither the block nor the limit.
def lim(t) = (print "<lim>"; t)
s = "a"
s&.upto("b") { }
r = s&.upto("b") { |x| x }
p r
p(s&.upto("b") { |x| print x })
n = ARGV.empty? ? nil : "a"
p(n&.upto(lim("b")) { |x| print x })
def first_with(a, i) = a.find { |x| x.start_with?(i) }
p(first_with(["ab"], "z")&.upto("ad") { |x| print x })
p(first_with(["ab"], "a")&.upto(lim("ad")) { |x| print x })
