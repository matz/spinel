# super with no superclass method goes to method_missing, under a
# SimpleDelegator to the target.
require "delegate"
def t(n)
  puts "#{n} #{yield.inspect}"
rescue => e
  puts "#{n} #{e.class}: #{e.message.sub(/ for .*/, "")}"
end
class Route
  def path = "p"
  def find(n = 0) = "found #{n}"
  def state = :on
  def dump(a, k: 1) = [a, k]
  def left = yield
end
class W < SimpleDelegator
  def path = "w/" + super
  def find(n) = [super, super()]
  def state = [:wrapped, super]
  def dump(a, k: 2) = super
  def left = super
  def zork = super
  def respond_to_missing?(m, priv = false) = m == :ghost || super
  def method_missing(m, *a, &b) = m == :ghost ? "boo" : super
end
w = W.new(Route.new)
t(:path) { w.path }
t(:find) { w.find(3) }
t(:state) { w.state }
t(:dump) { w.dump(1, k: 5) }
t(:left) { w.left { 6 } }
t(:zork) { w.zork }
t(:ghost) { [w.ghost, w.respond_to?(:ghost), w.respond_to?(:path), w.respond_to?(:nope)] }
t(:missing) { w.nope }
class Mm < BasicObject
  def method_missing(n, *a) = "mm #{n} #{a}"
  def path = super
  def find(*) = super
end
t(:basic_path) { Mm.new.path }
t(:basic_find) { Mm.new.find(1) }
class Plain
  def method_missing(n, *a) = "mm #{n} #{a}"
  def path = super
  def hex = super
  def state = super
  def self.method_missing(n, *a) = "class mm #{n}"
  def self.zork = super
end
t(:plain_path) { Plain.new.path }
t(:plain_hex) { Plain.new.hex }
t(:plain_state) { Plain.new.state }
t(:plain_class) { Plain.zork }
class None
  def path = super
  def state = super
end
t(:none_path) { None.new.path }
t(:none_state) { None.new.state }
class V < SimpleDelegator
  def send(*a) = super
  def size = super
end
t(:send) { [V.new([1, 2]).send(:size), V.new([1]).size] }
# the keywords of a call reach the target as keywords
def t(n)
  puts "#{n} #{yield.inspect}"
rescue => e
  puts "#{n} #{e.class}: #{e.message}"
end
class Keywords
  def path(*a, **k) = [a, k]
  def opt(a, b = nil, k: 0) = [a, b, k]
  def last(h) = h
  def blk(a, k: 0) = [a, k, yield]
end
class Passed < SimpleDelegator
  def path(*a, **k) = super
  def opt(a, k: 9) = super
  def last(h) = super
  def blk(*, **, &) = super
end
class Dots < SimpleDelegator
  def path(...) = super
  def opt(...) = super
end
class Explicit < SimpleDelegator
  def path(*a, **k) = super(*a, **k)
  def opt(*a, **k, &b) = super(*a, **k, &b)
end
[Passed, Dots, Explicit, SimpleDelegator].each do |c|
  o = c.new(Keywords.new)
  t(:path) { o.path(1, k: 2) }
  t(:positional) { o.path(1, {k: 2}) }
  t(:empty) { o.path }
  t(:opt) { o.opt(1, k: 2) }
  t(:opt_hash) { o.opt(1, {k: 2}) }
  t(:default) { o.opt(1) }
  t(:last) { o.last({k: 2}) }
  t(:block) { o.blk(1, k: 2) { 3 } }
end
# and through the methods of DelegateClass
class Classed < DelegateClass(Keywords); end
class Supered < DelegateClass(Keywords)
  def path(*a, **k) = super
  def opt(...) = super
end
[Classed, Supered, DelegateClass(Keywords)].each do |c|
  o = c.new(Keywords.new)
  t(:path) { o.path(1, k: 2) }
  t(:positional) { o.path(1, {k: 2}) }
  t(:empty) { o.path }
  t(:opt) { o.opt(1, k: 2) }
  t(:opt_hash) { o.opt(1, {k: 2}) }
  t(:last) { o.last({k: 2}) }
  t(:block) { o.blk(1, k: 2) { 3 } }
end
