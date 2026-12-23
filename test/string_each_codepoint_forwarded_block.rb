# A block forwarded to String#each_codepoint (`s.each_codepoint(&b)`) ran
# no turn on a value whose type is open, where each_char and each_byte
# forwarded theirs; CRuby yields each codepoint to it.
def fwd(s, &b) = s.each_codepoint(&b)
def anon(s, &) = s.each_codepoint(&)
boxed = ["aé", 1].first
r = []
p fwd(boxed) { |c| r << c }, r
r = []
fwd("xyz") { |c| r << c }
p r
r = []
anon(boxed) { |c| r << c }
p r
# a break leaves the walk early
p(fwd(["héllo", 1].first) { |c| break c if c > 127 })
# no block: an Enumerator
p fwd(boxed).to_a
