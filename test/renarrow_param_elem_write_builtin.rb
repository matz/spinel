# A Float stored through an Array parameter into what read as an
# Array[Integer] is decided in the re-narrow (the store is held until then),
# so while the fixpoint ran, `x.fdiv(2)`, `x.gcd(3)` and the block's
# `e.fdiv(2)` read an Integer receiver and were rewritten onto the Integer
# builtin's copy. The re-narrow takes them back onto the receiver's
# dispatch once the store widens the Array, in every overflow mode: under
# --int-overflow=promote, too, they ran the Integer copy on the Float
# (`7.5.fdiv(2)` printed 3.5, `7.5.gcd(3)` 1.5).
module Tool
  def self.put(a, v)
    a[1] = v
    0
  end
end

def num(i) = i.odd? ? 15 : 7.5

buf = Array.new(3, 7)
Tool.put(buf, num(ARGV.size + 2))
x = buf.fetch(1)
p buf
p x.fdiv(2)
begin
  p x.gcd(3)
rescue NoMethodError => e
  p e.class
end
p buf.map { |e| e.fdiv(2) }
