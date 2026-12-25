# A yield stored into a local is not a dropped value when an implicit
# operator read, a captured proc read, or the assignment expression itself
# consumes it.
class W
  def initialize(v) = @v = v
  attr_reader :v
  def inspect = "W(#{@v})"
  def to_s = "W(#{@v})"
end

class OpEach
  def each
    r = yield
    r
    r += 1
    nil
  end
end

class AsnEach
  def each
    puts(r = yield)
    r
    nil
  end
end

class CapEach
  def self.each
    r = yield
    r
    define_singleton_method(:saved) { r }
    nil
  end
end

ta = [W.new(1)]
begin
  OpEach.new.each { ta.push(W.new(2)) }
rescue TypeError => e
  p [e.class, e.message]
end
p ta.map(&:v)

ba = [W.new(3)]
AsnEach.new.each { ba.push(W.new(4)) }
p ba.map(&:v)

ca = [W.new(5)]
CapEach.each { ca.push(W.new(6)) }
p ca.map(&:v), CapEach.saved.map(&:v)
