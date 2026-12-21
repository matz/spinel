class Gone
  def initialize(h) = @h = h

  def eql?(other)
    @h.delete(:bad)
    true
  end

  def ==(other)
    @h.delete(:bad)
    true
  end

  def hash = 1
end

class Boom
  def eql?(other) = raise("boom")
  def ==(other) = raise("boom")
  def hash = 1
end

class Entries < Hash
  def eql?(other) = super
  def ==(other) = super

  def to_s = "entries"
end

def pair(value)
  a = Entries.new
  b = Entries.new
  a[:first] = value.call(a)
  a[:bad] = 1
  b[:first] = Object.new
  b[:bad] = 2
  [a, b]
end

a, b = pair(->(h) { Gone.new(h) })
p a.eql?(b)
p a.keys

a, b = pair(->(h) { Gone.new(h) })
p a == b
p a.keys

a, b = pair(->(h) { Boom.new })
begin
  a.eql?(b)
rescue => e
  p e.message
end
p a.eql?(a.dup)
p a.keys

class Pause
  def eql?(other)
    Fiber.yield :paused
    true
  end

  def hash = 1
end

class Counted < Hash
  @@calls = 0
  def self.calls = @@calls

  def ==(other)
    @@calls += 1
    super
  end

  def eql?(other) = super
end

x = Counted.new
y = Counted.new
x[:first] = Pause.new
y[:first] = Object.new
fiber = Fiber.new { x.eql?(y) }
p fiber.resume
before = Counted.calls
p [x] == [y]
p Counted.calls - before
p fiber.resume
p [x] == [y]
p Counted.calls - before

u = Counted.new
v = Counted.new
u[:first] = Pause.new
v[:first] = Object.new
f1 = Fiber.new { u.eql?(v) }
f2 = Fiber.new { u.eql?(v) }
p f1.resume
p f2.resume
p f1.resume
p f2.resume
