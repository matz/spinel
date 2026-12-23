# Fiber#raise and Thread#raise with cause: keep the other keywords, as one Hash argument

class Coded < StandardError
  attr_reader :code
  def initialize(m = "d", code: 1) = (@code = code; super(m))
end

f = Fiber.new { begin; Fiber.yield; rescue Coded => e; p [e.message, e.code, e.cause]; end }
f.resume
h = {code: 7, cause: nil}
f.raise(Coded, **h)
p h

t = Thread.new { begin; sleep; rescue Coded => e; p [e.message, e.code, e.cause]; end }
Thread.pass until t.status == "sleep"
t.raise(Coded, code: 8, cause: IOError.new("c"))
t.join

# an exception named as its own cause is raised with none, whatever it had
e = begin; begin; raise "first"; rescue; raise IOError, "e"; end; rescue IOError => x; x; end
g = Fiber.new { begin; Fiber.yield; rescue IOError => x; p x.cause; end }
g.resume
g.raise(e, cause: e)
