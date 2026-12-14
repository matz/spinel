# spinel: gc-stress
class First
  def self.new(a = [1], b = [2], &blk)
    blk.call(a, b)
  end
end

class Second
  def self.new(a = [3], b = [4])
    yield b, a
  end
end

def query(k)
  k.new { |a, b| a + b }
end

def explicit(k, &blk)
  k.new([5], &blk)
end

p query(First)
p query(Second)
p explicit(First) { |a, b| b + a }
p explicit(Second) { |a, b| b + a }
