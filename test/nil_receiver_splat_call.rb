# A variable that holds nil or an object of one class: a call with a splat of a method nil has too is NilClass's own for
# nil. The class's method ran with no object.
class Bag
  def to_h(*r) = [:bag, r]
  def to_a(*r) = [:bag_a, r]
  def to_s(*r) = "bag"
  def inspect(*r) = "BAG"
  def to_i(*r) = 77
  def to_f(*r) = 7.5
  def foo(*r) = :foo
  def nil?(*r) = :odd
  def rationalize(*r) = :rat
  def dup(*r) = :dup
  def instance_of?(*r) = :io
  def to_c(*r) = :c
end
def try = (p yield) rescue puts("#{$!.class}: #{$!.message}")
def h(t, *a) = t.to_h(*a)
def a(t, *a) = t.to_a(*a)
def s(t, *a) = t.to_s(*a)
def i(t, *a) = t.inspect(*a)
def ti(t, *a) = t.to_i(*a)
def tf(t, *a) = t.to_f(*a)
def fo(t, *a) = t.foo(*a)
def n(t, *a) = t.nil?(*a)
def ra(t, *a) = t.rationalize(*a)
def du(t, *a) = t.dup(*a)
def io(t, *a) = t.instance_of?(*a)
def tc(t, *a) = t.to_c(*a)
try { h(nil) }
try { h(Bag.new) }
try { h(nil, 1) }
try { h(Bag.new, 1) }
try { a(nil) }
try { a(Bag.new) }
try { a(nil, 1) }
try { s(nil) }
try { s(Bag.new) }
try { i(nil) }
try { i(Bag.new) }
try { ti(nil) }
try { ti(Bag.new) }
try { tf(nil) }
try { tf(Bag.new) }
try { fo(nil) }
try { fo(Bag.new) }
try { n(nil) }
try { n(Bag.new) }
try { ra(nil) }
try { ra(Bag.new) }
try { du(nil) }
try { du(Bag.new) }
try { io(nil, NilClass) }
try { io(Bag.new, 1) }
try { tc(nil) }
try { tc(Bag.new) }

# a forwarder's send, a splat after an argument, and a block
def fwd(t, m, *a, &b) = t.__send__(m, *a, &b)
def wants(t, *a) = t.respond_to?(:foo, *a)
def kind(t, *a) = t.kind_of?(*a)
def same(t, *a) = t.eql?(*a)
def sent(t, *a) = t.public_send(:to_a, *a)
[nil, Bag.new].each { |t| t }
%i[to_h to_a to_s to_i inspect nil?].each do |m|
  try { fwd(nil, m) }
  try { fwd(Bag.new, m) }
end
try { fwd(nil, :to_a, 1) }
try { fwd(nil, :foo) }
try { wants(nil) }
try { wants(Bag.new, true) }
try { kind(nil, NilClass) }
try { kind(Bag.new, NilClass) }
try { kind(nil) }
try { same(nil, nil) }
try { same(Bag.new, nil) }
try { sent(nil) }
try { sent(Bag.new, 3) }

class Holder
  attr_accessor :bag
  def list(*a) = @bag.to_a(*a)
end
h = Holder.new
try { h.list }
h.bag = Bag.new
try { h.list(1, 2) }
