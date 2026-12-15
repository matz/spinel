# Hash.ruby2_keywords_hash returns a flagged copy of a Hash, and
# Hash.ruby2_keywords_hash? reads the flag

h = { a: 1 }
f = Hash.ruby2_keywords_hash(h)
p f.equal?(h), f == h
p Hash.ruby2_keywords_hash?(h), Hash.ruby2_keywords_hash?(f)
p Hash.ruby2_keywords_hash?(f.merge({})), Hash.ruby2_keywords_hash?(f.to_h)
p f.instance_variables, f.frozen?, f.inspect
p Hash.ruby2_keywords_hash?(Hash.ruby2_keywords_hash(f.freeze))
p Hash.ruby2_keywords_hash?({}), Hash.ruby2_keywords_hash?(Hash.ruby2_keywords_hash({}))

d = Hash.ruby2_keywords_hash(Hash.new(5))
p d.default, d[:x]

[1, nil, "s", [1]].each do |v|
  begin
    Hash.ruby2_keywords_hash(v)
  rescue TypeError => e
    p e.message
  end
  begin
    Hash.ruby2_keywords_hash?(v)
  rescue TypeError => e
    p e.message
  end
end
begin
  Hash.ruby2_keywords_hash?
rescue ArgumentError => e
  p e.message
end

# Module#ruby2_keywords: the keywords of a call arrive as a flagged Hash at
# the end of the rest, and a splat that ends with a flagged Hash passes it as
# keywords to a method that takes keywords
class Job
  ruby2_keywords def initialize(*arguments)
    @arguments = arguments
  end
  attr_reader :arguments

  def perform(a, b:) = [a, b]
  def opt(a, h = {}) = [a, h]
  def rest(*a) = a
  def kwrest(*a, **k) = [a, k]
end

j = Job.new(1, b: 2)
p j.arguments, Hash.ruby2_keywords_hash?(j.arguments.last)
p j.perform(*j.arguments)
p j.perform(*j.arguments.dup)
p j.opt(*j.arguments)
p j.kwrest(*j.arguments)
p j.rest(*j.arguments)
p Hash.ruby2_keywords_hash?(j.rest(*j.arguments).last)
p j.arguments.last, Hash.ruby2_keywords_hash?(j.arguments.last)

# a copy of the flagged Hash is positional
last = j.arguments.last
[last.dup, last.merge({}), last.to_h.dup].each do |h|
  p Hash.ruby2_keywords_hash?(h)
  begin
    j.perform(1, *[h])
  rescue ArgumentError => e
    p e.message
  end
end
p Hash.ruby2_keywords_hash?(last.to_h)

# a call without a splat, and explicit keywords, take the Hash as it is
f = Hash.ruby2_keywords_hash({ b: 3 })
begin
  j.perform(1, f)
rescue ArgumentError => e
  p e.message
end
p j.kwrest(*[1, f], c: 4)
p j.perform(*[1, f])
p j.perform(*[1], **f)
p j.kwrest(*[f])
p j.kwrest(*[Hash.ruby2_keywords_hash({})])

# the Hash passes through delegation by a splat
class Delegator1
  def initialize(target) = @target = target
  ruby2_keywords def method_missing(name, *args, &blk) = @target.send(name, *args, &blk)
  def respond_to_missing?(*) = true
end
p Delegator1.new(j).perform(5, b: 6)

# the Active Job shape: serialize and deserialize the arguments
class Serial
  ruby2_keywords def initialize(*arguments)
    @arguments = arguments
  end

  def serialize
    @arguments.map { |a| a.is_a?(Hash) && Hash.ruby2_keywords_hash?(a) ? { "kw" => a.transform_keys(&:to_s) } : a }
  end

  def deserialize(data)
    @arguments = data.map do |a|
      a.is_a?(Hash) && a.key?("kw") ? Hash.ruby2_keywords_hash(a["kw"].transform_keys(&:to_sym)) : a
    end
  end

  def perform_now = perform(*@arguments)
  def perform(a, b:) = [a, b]
end
s = Serial.new(1, b: 2)
data = s.serialize
p data
t = Serial.allocate
t.deserialize(data)
p t.perform_now

# a method that takes keywords is not flagged
class Skip
  ruby2_keywords def kw(*a, k: 1) = [a, k]
  ruby2_keywords def plain(a) = a
end
p Skip.new.kw(1, k: 2), Skip.new.plain({ x: 1 })

# at the top level
ruby2_keywords def top(*a) = a
p Hash.ruby2_keywords_hash?(top(1, z: 2).last)
begin
  Class.new { ruby2_keywords :nope }
rescue NameError => e
  p e.class
end

# review rows
def row(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue Exception => e
  puts "#{l}: #{e.class}: #{e.message.sub(/0x\h+/, "XX")}"
end
class KeyH
  def initialize = @n = 0
  def hash = (@n += 1) > 1 ? raise("hash called again") : 1
  def eql?(o) = equal?(o)
end
class RH < Hash; end
class RBase; def f(*a) = a; end
class RSub < RBase; end
class R2 < Hash; end
row("copy keeps keys") { k = KeyH.new; h = {k => 1}; Hash.ruby2_keywords_hash?(Hash.ruby2_keywords_hash(h)) }
row("api with block") { [Hash.ruby2_keywords_hash({}) { 1 }, Hash.ruby2_keywords_hash?({}) { 1 }] }
row("api keeps class, ivar, default") do
  h = RH.new(5)
  h.instance_variable_set(:@x, 3)
  k = Hash.ruby2_keywords_hash(h)
  [k.class, k.instance_variable_get(:@x), k.default, Hash.ruby2_keywords_hash?(k), Hash.ruby2_keywords_hash?(h)]
end
row("no names") { Class.new { ruby2_keywords } }
row("singleton method") do
  c = Class.new { class << self; def f(*a) = a; ruby2_keywords :f; end }
  Hash.ruby2_keywords_hash?(c.f(x: 1).last)
end
$VERBOSE = nil
row("inherited method") { RSub.class_eval { ruby2_keywords :f }; Hash.ruby2_keywords_hash?(RSub.new.f(x: 1).last) }
row("inherited, then a missing name") { RSub.class_eval { ruby2_keywords :f, :nope } }
row("define_method body") do
  c = Class.new { def tgt(x:) = x; define_method(:f) { |*a| tgt(*a) }; ruby2_keywords :f }
  c.new.f(x: 4)
end
row("define_method with keywords") do
  c = Class.new { define_method(:f) { |*a, k: 1| a }; ruby2_keywords :f }
  c.new.f({x: 1}) 
end
$VERBOSE = false
row("alias") do
  c = Class.new { def f(*a) = a; alias g f; ruby2_keywords :g }
  o = c.new
  [Hash.ruby2_keywords_hash?(o.f(x: 1).last), Hash.ruby2_keywords_hash?(o.g(x: 1).last)]
end
row("module_function copy") do
  m = Module.new { def f(*a) = a; module_function :f; ruby2_keywords :f }
  Hash.ruby2_keywords_hash?(m.f(x: 1).last)
end
row("frozen class") { c = Class.new { def f(*a) = a }; c.freeze; c.send(:ruby2_keywords, :f) }
row("redefined method") do
  c = Class.new { def f(*a) = a; ruby2_keywords :f; def f(*a) = a }
  Hash.ruby2_keywords_hash?(c.new.f(x: 1).last)
end
row("block in a flagged method") do
  c = Class.new { def f(*a) = proc { |*b| b }.call(x: 1); ruby2_keywords :f }
  [Hash.ruby2_keywords_hash?(c.new.f(y: 2).last), Hash.ruby2_keywords_hash?(c.new.f.last)]
end
def kwm(x:) = x
row("trailing empty splat") { f = Hash.ruby2_keywords_hash({x: 1}); kwm(*[f], *[]) }
row("trailing empty keyword splat") { f = Hash.ruby2_keywords_hash({x: 1}); kwm(*[f], **{}) }
