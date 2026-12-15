# spinel: gc-stress
# An allocating default must not run ahead of an earlier scalar default.
class Probe
  def self.mark(i)
    p i
    [i]
  end
end

class Factory
  def self.new(a = Probe.mark(1).first, b = Probe.mark(2))
    [a, b]
  end
end

class OtherFactory
  def self.new(a = Probe.mark(3).first, b = Probe.mark(4))
    [b, a]
  end
end

def query(k)
  k.new
end

p query(Factory)
p query(OtherFactory)

class Regular
  def initialize(x, a = Probe.mark(5).first, b = Probe.mark(6))
    p [x, a, b]
  end
end

def build(k)
  k.new(7)
end

build(Regular)
