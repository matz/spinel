# A method that calls through a base-typed receiver reaches every reachable
# subclass override (direct, via an included module, or via an alias) in C's
# virtual-dispatch switch. A subclass method that reaches itself or forms a
# cycle through such a call must not be forced inline (gcc refuses a recursive
# always_inline).

class Sink
  def feed(x) = x
end

class Wrapper < Sink
  def initialize(inner = nil) = (@inner = inner)

  def feed(x)
    if @inner
      @inner.feed(x + 1)
    else
      x
    end
  end
end

s = Sink.new
w = Wrapper.new(s)
w2 = Wrapper.new
p s.feed(1)
p w.feed(1)
p w2.feed(1)

# Mutual recursion across two subclasses via a base-typed receiver:
class Base
  def ping(n) = n
  def pong(n) = n
end

class Left < Base
  def initialize(peer = nil) = (@peer = peer)
  def ping(n) = @peer && n > 0 ? @peer.pong(n - 1) : n
end

class Right < Base
  def initialize(peer = nil) = (@peer = peer)
  def pong(n) = @peer && n > 0 ? @peer.ping(n - 1) : n + 10
end

b = Base.new
l = Left.new(b)
r = Right.new(b)
p b.ping(2)
p l.ping(2)
p r.pong(2)

# Included module override on a subclass:
class StepBase
  def step(x) = x
end

module StepMod
  def step(x) = @next ? @next.step(x + 2) : x
end

class StepSub < StepBase
  include StepMod
  def initialize(nxt = nil) = (@next = nxt)
end

sb = StepBase.new
ss = StepSub.new(sb)
ss2 = StepSub.new
p sb.step(3)
p ss.step(3)
p ss2.step(3)

# Alias on a subclass:
class AliasBase
  def go(x) = x
end

class AliasSub < AliasBase
  def initialize(nxt = nil) = (@next = nxt)
  def real_go(x) = @next ? @next.go(x + 5) : x
  alias go real_go
end

ab = AliasBase.new
as1 = AliasSub.new(ab)
as2 = AliasSub.new
p ab.go(4)
p as1.go(4)
p as2.go(4)
