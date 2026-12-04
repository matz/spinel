# String#chars, bytes, lines, codepoints and grapheme_clusters handed a
# block as `&b` (a method's own, maybe none, or a Proc): with one they call
# it with each element and answer the receiver, without one the Array.

def ch(s, &b) = s.chars(&b)
def by(s, &b) = s.bytes(&b)
def li(s, &b) = s.lines(&b)
def li2(s, sep, &b) = s.lines(sep, &b)
def cp(s, &b) = s.codepoints(&b)
def gc(s, &b) = s.grapheme_clusters(&b)
p ch("ab")
p(ch("ab") { |x| print x.upcase })
p by("ab")
p(by("ab") { |x| print x + 1, " " })
p li("a\nb\n")
p(li("a\nb\n") { |x| print x.upcase })
p(li2("a-b", "-") { |x| print x, ";" })
p cp("ab")
p(cp("ab") { |x| print x, " " })
p gc("ab")
p(gc("ab") { |x| print x * 2 })

pr = proc { |x| print "<", x, ">" }
p("xy".chars(&pr))
p("xy".bytes(&pr))

def ch_splat(s, *a, &b) = s.chars(*a, &b)
p ch_splat("ab")
p(ch_splat("ab") { |x| print x })
