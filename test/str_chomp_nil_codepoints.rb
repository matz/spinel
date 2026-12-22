# String#chomp(nil) removes nothing but answers a copy, as CRuby's does:
# `s.chomp(nil).equal?(s)` is false. Spinel answered the receiver itself.

s = +"abc\n"
c = s.chomp(nil)
p c, c.equal?(s), s.chomp(nil).frozen?
f = "abc".freeze
p f.chomp(nil), f.chomp(nil).equal?(f), f.chomp(nil).frozen?
p "abc\r\n".chomp(nil), "".chomp(nil)

# String#each_codepoint reached through send(:each_codepoint) with a block
# raised NotImplementedError: the written call is renamed to codepoints
# before it is emitted, and the one a send retargets kept its name, which
# the emitter's table did not hold.
r = []
s = "aé"
p s.send(:each_codepoint) { |c| r << c }.equal?(s), r
r = []
p "abcd".send(:each_codepoint) { |c| r << c }, r
p "ab".send(:each_codepoint).to_a, "ab".__send__(:each_codepoint).to_a
r = []
"\u{13}\u{7711}\u{1010}".send(:each_codepoint) { |n| r << n }
p r, r.map { |n| n.chr(Encoding::UTF_8) }.join == "\u{13}\u{7711}\u{1010}"

# The walk yields what comes before a broken byte sequence, then raises.
def e; yield; rescue ArgumentError => x; "#{x.class}: #{x.message}"; end
r = []
p e { "aé\xffb".send(:each_codepoint) { |c| r << c } }, e { "aé\xffb".each_codepoint { |c| r << c } }, r
n = 0
p e { "é\xe3\x81".codepoints { n += 1 } }, n, e { "aé\xff".codepoints }
# A boxed String with a broken sequence: the valid prefix's turns, then the error, with a parameter or none.
bx = ["a\xffb", 1].first
r = []
n = 0
p e { bx.each_codepoint { |c| r << c } }, r, e { bx.each_codepoint { n += 1 } }, n
