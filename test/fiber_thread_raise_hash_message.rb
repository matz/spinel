# Fiber#raise and Thread#raise: a TypeError once cause: ran, a Hash of the call's own as the message, and a module's raise
f = Fiber.new { Fiber.yield }
f.resume
seen = :before
begin; f.raise(100, cause: (seen = nil)); rescue TypeError => e; p e.message; end
p seen
seen = :before
v = [100, "s"][ARGV.size]
begin; f.raise(v, cause: (seen = nil)); rescue TypeError => e; p e.message; end
p seen
class Em < StandardError
  attr_reader :h
  def initialize(h) = (h[:changed] = 1; @h = h; super("made"))
end
h = { data: 42 }
t = Thread.new { begin; sleep; rescue Em => e; [e.message, e.h]; end }
Thread.pass until t.stop?
t.raise(Em, **h)
p t.value, h
h = { data: 1, cause: IOError.new("why") }
t = Thread.new { begin; sleep; rescue Em => e; [e.message, e.h, e.cause.message]; end }
Thread.pass until t.stop?
t.raise(Em, **h)
p t.value, h.keys
module Un; def raise(*x) = x; end
module Mi; def other = 1; end
class Fiber; include Mi; end
class Us; include Un; end
def m(f, *a, &b) = f.raise(*a, &b)
f = Fiber.new { begin; Fiber.yield; rescue => e; [e.class, e.message]; end }
f.resume
p m(f, "oops")
class Ei < StandardError; def initialize(m = "dflt") = super("own #{m}"); end
g = Fiber.new { begin; Fiber.yield; rescue => e; e.message; end }
g.resume
p g.raise(Ei), Us.new.raise(1)
k = Fiber.new { begin; Fiber.yield; rescue Em => e; [e.message, e.h, e.cause.message]; end }
k.resume
p k.raise(Em, { z: 1 }, cause: IOError.new("fib"))
