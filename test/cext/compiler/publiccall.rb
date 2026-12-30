require_relative "publiccall"
class Target
  def add(a, b) = a + b
  protected def guarded = 1
  private def hidden = 2
end

t = Target.new
p PublicCall.invoke(t, :add, 2, 5)
[:guarded, :hidden, :missing].each do |name|
  begin
    p PublicCall.invoke(t, name)
  rescue NoMethodError => e
    p [e.name, e.receiver.equal?(t)]
  end
end
p PublicCall.mapped([1, 2], proc { |x| x * 2 })
p PublicCall.selected([1, 2, 3]) { |x| x > 1 }
p PublicCall.mapped([-1, -2], :abs)
class Hidden
  private def map = yield(1)
  protected def select = yield(2)
end

begin
  p PublicCall.mapped(Hidden.new, ->(x) { x + 1 })
rescue NoMethodError => e
  p e.name
end
begin
  p PublicCall.selected(Hidden.new) { true }
rescue NoMethodError => e
  p e.name
end
p PublicCall.mapped([3, 4], nil).to_a

class Caller
  def initialize(*args, **opts)
    @args = args
    @opts = opts
  end
  def map(&b) = b.call(*@args, **@opts) { |x| x * 3 }
end
class Shape
  def map(&b) = [b.arity, b.lambda?, b.parameters]
end
class Keyed
  def scale(x:) = x
  def table(h) = h
  def each_with(a, k: 0, &b) = [a, k, b.call(a)]
  private def hidden = 2
end
k = Keyed.new
p PublicCall.mapped(Caller.new([1, 2]), :map)
p PublicCall.mapped(Caller.new(k, x: 7), :scale)
p PublicCall.mapped(Caller.new(k, {x: 7}), :table)
p PublicCall.mapped(Caller.new(k, 4, k: 2), :each_with)
p PublicCall.mapped(Shape.new, :map)
[Caller.new(k), Caller.new(5)].each do |c|
  begin
    p PublicCall.mapped(c, :hidden)
  rescue NoMethodError => e
    p [e.name, e.message]
  end
end
begin
  PublicCall.mapped(Caller.new(k, {x: 7}), :scale)
rescue ArgumentError => e
  p e.message
end
begin
  PublicCall.mapped(Caller.new, :abs)
rescue ArgumentError => e
  p e.message
end

# a Symbol block's receiver is the keywords when nothing else is passed
class Hash
  def doubled(by: 2) = transform_values { |v| v * by }
  def blocked(&b) = [size, b && b.call(4)]
  private def secret = 1
end
class Plain
  def initialize(*args, **opts)
    @args = args
    @opts = opts
  end
  def map(&b) = b.call(*@args, **@opts)
end
class Yielder
  def initialize(*args, **opts)
    @args = args
    @opts = opts
  end
  def map = yield(*@args, **@opts)
end
class Lit
  def map = [yield(a: 7), yield({ b: 8 }), yield({ c: 9 }, **{}), yield("d" => 7), yield("e" => 8, f: 9)]
end
def try
  p yield
rescue ArgumentError, NoMethodError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
[Caller, Plain, Yielder].each do |c|
  puts c
  try { PublicCall.mapped(c.new(a: 7), :keys) }
  try { PublicCall.mapped(c.new(a: 7, b: 2), :doubled) }
  try { PublicCall.mapped(c.new(a: 7), :blocked) }
  try { PublicCall.mapped(c.new({ a: 7 }), :secret) }
  try { PublicCall.mapped(c.new({ a: 7 }), :nope) }
  try { PublicCall.mapped(c.new({ a: 7 }), :keys) }
  try { PublicCall.mapped(c.new({ a: 7 }, by: 3), :doubled) }
  try { PublicCall.mapped(c.new({}), :size) }
  try { PublicCall.mapped(c.new({}), :blocked) }
  try { PublicCall.mapped(c.new, :keys) }
  try { PublicCall.mapped(c.new(nil), :to_a) }
  try { PublicCall.mapped(c.new([3, 1]), :sort) }
  try { PublicCall.mapped(c.new([3, 1], [4]), :+) }
  try { PublicCall.mapped(c.new(a: 7), :itself) }
  try { PublicCall.mapped(c.new(a: 7), :to_a) }
end
try { PublicCall.mapped(Lit.new, :keys) }
try { PublicCall.mapped(Lit.new, :size) }
