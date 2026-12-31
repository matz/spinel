# `:s.to_s <=> obj` is String#<=>, which asks the operand. `:s <=> obj` is nil.
class Seven
  def <=>(o) = 7
end
class Back
  def <=>(s) = s <=> self
end
class Bare; end

def id(x) = x
def sym = :abc

local = [:abc, :d][ARGV.size]
o = Seven.new

p(:abc.to_s <=> o)
p(local.to_s <=> o)
p(sym.to_s <=> o)
p(id(:abc).to_s <=> o)
p(:"a#{ARGV.size}".to_s <=> o)
p(__method__.to_s <=> o)
p(:abc.to_s <=> id(o))
p(sym.to_s <=> Bare.new)
p(:abc.to_s <=> Back.new)
s = :abc.to_s
p(s <=> o)

p(:abc <=> o)
p(local <=> o)
p(sym <=> o)
p(id(:abc) <=> o)
p(:"a#{ARGV.size}" <=> o)
p(__method__ <=> o)
p(:abc <=> id(o))
p(sym <=> Back.new)

p(:abc.to_s < o)
p(:abc.to_s >= o)
begin
  p(:abc < o)
rescue ArgumentError, NoMethodError => e
  puts e.class
end
