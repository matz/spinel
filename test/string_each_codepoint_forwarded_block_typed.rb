# String#each_codepoint on a String-typed receiver with a block handed on by `&b` raised
# NotImplementedError; with a literal block it is the codepoints walk
def cps(s, &b) = s.each_codepoint(&b)
r = []
p cps("hé") { |c| r << c }, r
p cps("hé").class, cps("hé").to_a, cps("").to_a

s = +"ab"
p cps(s) { }.equal?(s)

pr = proc { |c| r << c.chr(Encoding::UTF_8) }
r.clear
def via(s, pr) = s.each_codepoint(&pr)
p via("añ", pr), r

def first_wide(s, &b) = s.each_codepoint(&b)
p(first_wide("abçd") { |c| break c if c > 127 })

$got = []
def add(c) = $got << c
def via_m(s, m) = s.each_codepoint(&m)
p via_m("xy", method(:add)), $got

begin
  cps("a\xFFb".dup.force_encoding("UTF-8")) { |c| r << c }
rescue ArgumentError => e
  p e.message
end

def sym(s, &b) = s.each_codepoint(&b)
p sym("ab", &:even?)
# (the Symbol's method runs on each codepoint: an Integer has no upcase)
begin
  sym("ab", &:upcase)
rescue NoMethodError => e
  p e.message
end
