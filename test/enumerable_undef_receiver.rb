def raise(e)
  p :unexpected
end

class Seq
  include Enumerable
  def memo
    self.each_with_object(1) { p :unexpected }
  rescue NoMethodError => e
    p e.name, e.args
  end
end
class Child < Seq
end
class Op
  def to_str
    p :converted
    "+"
  end
end

def fold(x)
  x.reduce()
rescue ArgumentError => e
  p e.message
rescue NoMethodError => e
  p e.name, e.args, e.receiver.equal?(x)
end

def apply(x, op)
  x.inject(op)
rescue NoMethodError => e
  p e.name, e.args.size, e.args.first.equal?(op), e.receiver.equal?(x)
end

def tally(x)
  (p :recv; x).count((p :argument; ["x", 4].map { |a| a.to_s }.join))
rescue NoMethodError => e
  p e.name, e.args, e.receiver.equal?(x)
end

def deferred(x)
  p x.lazy.map { |i| i }.class, x.lazy.take(0).force
rescue NoMethodError => e
  p e.name, e.args, e.receiver.equal?(x)
end

s = Seq.new
c = Child.new
fold(c)
apply(c, Op.new)
tally(c)
deferred(c)
c.memo
class Child
  undef_method :reduce, :inject, :count, :lazy, :each_with_object
end
fold(c)
fold(s)
apply(c, Op.new)
tally(c)
p tally(["x4"])
deferred(c)
c.memo
p defined?((c.reduce))

# A typed receiver can still be nil, with its own lookup.
def maybe(x)
  p x.to_a
rescue NoMethodError => e
  p e.name
end
class Child
  undef_method :to_a, :find
end
maybe(nil)
maybe(c)
class NilClass
  def reduce(a, b)
    p :unexpected
  end
  undef_method :reduce
end
def nullable(x)
  (p :recv; x).reduce(20, :+)
rescue NoMethodError => e
  p e.name, e.args, e.receiver.equal?(x)
end
nullable(nil)
nullable(c)

# A boxed Array still takes its own block even when Child lost find.
def search(x)
  p x.find((p :tick; nil)) { true }
  p x.each_with_object([]) { |item, memo| memo << item }
end
search([1])
search([:a])

# A subclass's undef must not insert each before its parent's arity check.
class Root
  include Enumerable
end
class Leaf < Root
  undef reduce
end
p (Root.new.reduce() rescue $!.class)
p (Leaf.new.reduce() rescue $!.class)
