# super into Kernel's and BasicObject's methods from a subclass of a builtin

class Rel < Array
  def then(&b) = super(&b)
  def tap(&b) = super
  def itself = super
  def class = super
  def nil? = super
  def !() = super
  def frozen? = super
  def object_id = super
  def is_a?(k) = super
  def respond_to?(*a) = super(*a)
end

class Opts < Hash
  def yield_self(&) = super(&)
  def tap(&blk) = super(&blk)
  def itself = super
  def nil? = super
end

class Name < String
  def then(&) = super(&)
  def tap(&b) = super
  def frozen? = super
  def itself = super
end

Pair = Struct.new(:a)
class Row < Pair
  def then(&b) = super(&b)
  def tap(&b) = super(&b)
  def itself = super
  def nil? = super
  def ===(o) = super
end

r = Rel.new
p r.then { |x| [x.class, x.equal?(r), 7] }
p r.tap { |x| x << 1 }
p r.tap { }.class
p r.itself.class, r.class, r.nil?, !r, r.frozen?
p r.object_id.class, r.is_a?(Array), r.respond_to?(:size)

h = Opts.new
p h.yield_self { |x| x.class }
p h.tap { |x| x[1] = 2 }
p h.itself.class, h.nil?

n = Name.new("ab")
p n.then { |x| x.class }
p n.tap { |x| x << "c" }
p n.frozen?, n.itself.class

w = Row.new(3)
p w.then { |x| [x.class, x.a] }
p w.tap { |x| x.a += 1 }.a
p w.itself.class, w.nil?, w === w

pr = proc { |x| x.class }
p r.then(&pr), h.yield_self(&pr), n.then(&:size)

# a class method's super with a block of its own runs that block
class Rel < Array
  def self.tap
    super { |x| puts :literal }
  end
end
Rel.tap { puts :caller }
p :after
