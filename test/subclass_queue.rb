# A subclass of Queue or SizedQueue: its methods, super into the
# queue's, the errors and what the class answers about itself.
class E < Queue; end
class I < Thread::Queue
  attr_reader :log
  def initialize(n) = (super(); @n = n; @log = [])
  def push(x) = (@log << [:push, x]; super)
  def pop(nb = false, timeout: nil) = (@log << :pop; super)
  def <<(x) = (@log << :shl; super)
  def close = (@log << :close; super)
end
class S < SizedQueue
  def initialize(n) = super(n + 1)
end
class Sub < I
  def pop(*) = [:sub, super]
end
e = E.new([1, "b"]); p e.size, e.pop, e.pop, e.pop(timeout: 0.01), e.empty?
p E.new(1..3).size
begin; E.new(5); rescue TypeError => x; p x.message; end
begin; E.new(nil); rescue TypeError => x; p x.message; end
i = I.new(3); i << 1; i.push(2); i.enq(3)
p i.pop, i.pop(timeout: 1), i.shift, i.close.equal?(i), i.pop, i.log
begin; i.push(4); rescue ClosedQueueError => x; p x.class, x.message; end
s = S.new(1); p s.max; s.push(1).push(2)
begin; s.push(3, true); rescue ThreadError => x; p x.message; end
p s.push(3, timeout: 0.01), s.size, s.length; s.max = 5; p s.max; p s.push(9).equal?(s)
begin; S.new; rescue ArgumentError => x; p x.message; end
begin; Class.new(SizedQueue) {}.new; rescue ArgumentError => x; p x.message; end
b = Sub.new(1); b.push(:z); p b.pop
begin; E.new.pop(true); rescue ThreadError => x; p x.message; end
begin; E.new.pop(true, timeout: 1); rescue ArgumentError => x; p x.message; end
p e.clear.equal?(e), e.num_waiting, e.closed?
class V < Queue; def own = 1; private def hid = 2; end
class W < Thread::SizedQueue; end
p V.superclass, W.superclass, V.ancestors.first(2), W.ancestors.first(3), V.instance_methods(false)
v = V.new
p v.instance_variables, v.inspect.sub(/0x\h+/, ""), v.is_a?(Queue), W.new(1).is_a?(Queue), W.new(1).is_a?(SizedQueue), v.is_a?(SizedQueue)
v.instance_variable_set(:@z, 4)
p v.instance_variables, v.own, v.respond_to?(:hid), v.respond_to?(:num_waiting), v.singleton_methods
p (v.methods - Object.new.methods - [:marshal_dump]).sort
begin; v.hid; rescue NoMethodError => x; p x.message; end
begin; v.dup; rescue NoMethodError => x; p x.message; end
begin; v.freeze; rescue TypeError => x; p x.message.sub(/0x\h+/, ""); end
K = Class.new(Queue)
p K.new([1]).pop, K.name, K.superclass
Impl = Thread::Queue
class Named < Impl; end
p Named.new([2]).pop, Named.superclass
class Shown < Queue; def initialize = nil; def inspect = "shown"; def to_s = "text"; end
begin; Shown.new.pop; rescue TypeError => x; p x.message; end
begin; Shown.new.freeze; rescue TypeError => x; p x.message; end
p Shown.new.num_waiting, Shown.new.closed?
class Slots < SizedQueue; end
def tried
  r = yield
  r.is_a?(Queue) ? :self : r
rescue TypeError, ArgumentError, ThreadError => x
  [x.class, x.message]
end
[false, true, nil, 0, 0.01, -1, "1", :a, []].each do |t|
  p [t, tried { V.new([1]).pop(timeout: t) }, tried { Slots.new(1).push(1, timeout: t) }]
  p [tried { V.new.pop(timeout: t) }, tried { Slots.new(1).push(1).push(2, timeout: t) }] unless t.nil?
  p [tried { V.new([1]).pop(true, timeout: t) }, tried { V.new.pop(true, timeout: t) }, tried { Slots.new(1).push(1).push(2, true, timeout: t) }]
end

# close before initialize has made the queue is kept
class NoSuper < Queue
  def initialize = nil
end
class NoSuperSized < SizedQueue
  def initialize = nil
end
[NoSuper.new, NoSuperSized.new].each do |q|
  p q.closed?, q.close.class, q.closed?, q.instance_variables
  begin
    q.push(1)
  rescue ClosedQueueError => e
    p e.message
  rescue TypeError => e
    p e.class
  end
end
class CloseFirst < Queue
  def initialize(items)
    close
    super(items)
  end
end
first = CloseFirst.new([1])
p first.closed?, first.pop, first.pop
class CloseFirstSized < SizedQueue
  def initialize
    close
    super(2)
  end
end
p CloseFirstSized.new.closed?

# an alias of an alias
Held = Queue
HeldAgain = Held
class ThroughTwo < HeldAgain; end
p ThroughTwo.new([2]).pop, ThroughTwo.superclass

# a second initialize empties the queue and keeps it closed
class Again < Queue
  def initialize(items = []) = super
  def again(*items)
    initialize(*items)
    self
  end
end
class AgainSized < SizedQueue
  def initialize(max) = super
end
again = Again.new
again.push(1)
again.again([2, 3])
p again.closed?, again.size
again.close
again.again
p again.closed?, again.size
begin
  again.push(4)
rescue ClosedQueueError => e
  p e.message
end
sized = AgainSized.new(1)
sized.close
sized.send(:initialize, 3)
p sized.closed?, sized.max, sized.size

# a program's own subclass of Thread::Queue's namesake is no String
class Thread
  class String; end
end
class NamedString < Thread::String; end
p NamedString.new.is_a?(String), NamedString.new.is_a?(Thread::String), ThroughTwo.new.is_a?(Queue), ThroughTwo.new.is_a?(Thread::Queue)

# an alias of initialize answers self, as the builtin's initialize does
class Reset < Queue
  def initialize(items = []) = super(items)
  alias reset initialize
  public :reset
end
class ResetSized < SizedQueue
  def initialize(max = 2) = super(max)
  alias reset initialize
  public :reset
end
class ResetBare < Queue
  alias reset initialize
  public :reset
end
items = Reset.new([1])
p items.reset([2, 3]).equal?(items), items.size
items.close
p items.reset.equal?(items), items.closed?
sized = ResetSized.new
p sized.reset.equal?(sized), sized.reset(5).max
sized.close
p sized.reset.equal?(sized), sized.closed?
bare = ResetBare.new
p bare.reset.equal?(bare)
