# h.transform_values!(&b) and transform_keys!(&b) on a Hash the compiler knows, b nil when the call runs: the
# receiver's own Enumerator, whose walk writes the Hash. The walk left it as it was, or raised NoMethodError.
def values!(h, &b) = h.transform_values!(&b)
h = { a: 1, b: 2 }
x = { "q" => 1.5 }
values!(h).each { |v| v * 10 }
p h
values!(x) { |v| v + 1 }
p x
values!(x).each { |v| v * 2 }
p x
class Reg
  def initialize; @h = { a: 1, b: 2 }; end
  attr_reader :h
  def up!(&b)
    return to_enum(:up!) unless b
    @h.transform_values!(&b)
    self
  end
  def ren!(&) = @h.transform_keys!(&)
  def safe!(&b) = @h&.transform_values!(&b)
end
r = Reg.new
r.up! { |v| v + 1 }
p r.h
r.up! { |v| "s#{v}" }
p r.h, r.h[:a]
r.ren! { |k| k.to_s }
p r.h
r.ren!.each { |k| k + "!" }
p r.h
p r.safe! { |v| v * 2 }
def pr(h, b) = h.transform_values!(&b)
q = { 1 => 2 }
p pr(q, ->(v) { v + 1 }), pr(q, nil).class, q
p pr(q, :to_s), q
def size_of(h, &b) = h.transform_values!(&b).size
p size_of({ a: 1 }) { |v| v }
