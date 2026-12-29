# A reader named as a method the language or a builtin asks an object for (to_s, to_str, to_proc, ...), or as a builtin's
# own conversion on a value known only at run time (to_h, to_i, sort, ...), answers there as a def of the name does.
class Hx
  attr_reader :to_h
  def initialize(v) = @to_h = v
end
class HxSub < Hx; end
def h(v) = v.to_h
p h(Hx.new([1, 2])), h({ b: 2 }), h(nil), h([[1, 2]]), h(HxSub.new(3)), Hx.new(4).to_h
def hs(v) = v.to_h.size
p hs(Hx.new([1, 2, 3])), hs({ b: 2 })

class Conv
  attr_accessor :a, :to_s, :b, :to_i
  attr_reader :to_a, :to_sym, :to_f, :to_r, :to_c, :sort, :uniq, :inspect
  def initialize
    @a, @b, @to_s, @to_i = 1, 2, "conv", 7
    @to_a, @to_sym, @to_f, @to_r, @to_c = [8, 9], :sy, 1.5, 2r, 3i
    @sort, @uniq, @inspect = "sorted", 5, "<conv>"
  end
end
c = Conv.new
puts c, "#{c}", [c, 1].join("-")
p c, [c]
def all(v) = [(v.to_s), (v.to_i rescue 0), (v.to_a rescue 0), (v.to_f rescue 0), (v.to_sym rescue 0), (v.to_r rescue 0), (v.to_c rescue 0)]
p all(c), all(3), all("4")
def so(v) = [v.sort, v.uniq]
p so(c), so([2, 1, 1]), [*c]
c.to_s = "again"
c.to_i = nil
c.a += 1
puts c
p c.to_i, c.a, c.b
p Conv.instance_methods(false).sort, c.respond_to?(:to_s), c.public_send(:to_a), c.method(:to_f).call
begin
  c.to_a(1)
rescue ArgumentError => e
  puts e.message
end

class Impl
  attr_reader :to_str, :to_ary, :to_int, :to_hash, :to_proc, :to_path
  def initialize
    @to_str, @to_ary, @to_int, @to_hash, @to_path = "str", [1, 2], 1, { k: 3 }, "dir/file"
    @to_proc = proc { |q| [:pr, q] }
  end
end
i = Impl.new
def kw(**o) = o
x, y = i
p "a" + i, x, y, [5, 6][i], kw(**i), [1].map(&i), File.basename(i)

class Hidden
  attr_reader :open
  private
  attr_reader :to_h, :to_s
  public
  def initialize = (@open, @to_h, @to_s = 1, 2, 3)
  def both = [to_h, to_s]
end
p Hidden.new.both, Hidden.private_instance_methods(false).sort, Hidden.new.open
begin
  h(Hidden.new)
rescue NoMethodError => e
  puts e.message.sub(/ for .*/, "")
end

module Named
  attr_reader :to_s
end
class Uses
  include Named
  def initialize = @to_s = "uses"
end
class Over < Uses
  def to_s = super + "!"
end
Point = Struct.new(:x) do
  attr_accessor :to_h
end
q = Point.new(1)
q.to_h = "ph"
puts Uses.new, Over.new, h(q)
class Meta
  class << self
    attr_accessor :to_s
  end
end
Meta.to_s = "single"
puts Meta, "#{Meta}"

# Kernel#Complex asks the reader
class Cplx
  attr_reader :to_c
  def initialize = @to_c = Complex(3, 4)
end
p Complex(Cplx.new)
