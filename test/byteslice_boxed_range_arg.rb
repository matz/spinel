# String#byteslice with a Range whose begin is held boxed (`bp..`, bp an
# Integer the analysis cannot type), on a String held boxed too: the Range
# arrives boxed, no row's guard holds it, and the Integer row converted it
# (TypeError: no implicit conversion of Range into Integer). A boxed Range
# is read as a Range at run time.
bp = [2, "z"][ARGV.size]
s = [1, "héllo"][ARGV.size + 1]
p s.byteslice(bp..), s.byteslice(bp..3), s.byteslice(bp...4), s.byteslice(..bp)
p s.byteslice(bp, 2), s.byteslice(bp)
p s.byteslice(bp..).encoding
nb = [nil, "z"][ARGV.size]
p s.byteslice(nb..), s.byteslice(nb..bp)

# ...an endpoint converted by the program's to_int, which may change the
# receiver meanwhile: the bytes are those after the conversion, as CRuby reads them
class Idx
  def initialize(n, grow) = (@n = n; @grow = grow)
  def to_int = (@grow << "!"; @n)
  def <=>(o) = @n <=> o.to_int
end
class Idx
end
t = [1, +"hello"][ARGV.size + 1]
p t.byteslice(Idx.new(1, t)..Idx.new(3, t)), t
p t.byteslice(Idx.new(0, t)), t
