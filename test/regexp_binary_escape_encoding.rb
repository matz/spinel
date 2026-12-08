# A //n pattern whose escape spells a byte past ASCII is BINARY and fixed;
# one whose escapes stay in ASCII is US-ASCII. A union over a BINARY operand
# is BINARY too, fixed with no //n of its own.
[/\xc2\xa1/n, /\xFF/n, /[\x80-\xBF]/n, /\377/n, /a\xff/n, /abc/n, /\x41/n, /[\x00-\x7f]/n].each do |r|
  p [r.encoding, r.options, r.fixed_encoding?]
end
p Regexp.new('([\x00-\xFF])', Regexp::IGNORECASE | Regexp::NOENCODING).encoding
p Regexp.new('abc', Regexp::NOENCODING).encoding
p(/\xFF#{/./}/n.encoding)
b = /\xFF/n
p b.source.encoding, b.to_s.encoding
p(/abc/n.to_s.encoding == Encoding::BINARY)

imp, exp, bin = /abc/, /[\x00-\x7f]/n, /[\x80-\xBF]/n
[Regexp.union(imp, exp, bin), Regexp.union(bin, imp, exp), Regexp.union(exp, bin, imp)].each do |u|
  p [u.encoding, u.options, u.fixed_encoding?]
end
p Regexp.union(imp, exp).encoding
p Regexp.union("\xff".b, "a").encoding
ops = [imp, bin]
p Regexp.union(ops).encoding
p Regexp.union(bin).encoding
p(Regexp.union(imp, bin) =~ "\xa0".b)
p(/\xFF/n =~ "a\xff".b)
p(Regexp.new(bin) == bin)

# a character spelled in byte escapes fixes the pattern as the character does
r = /\xE3\x81\x82/
p r.options
p r.fixed_encoding?
p r.encoding
p r.match?("あ")
