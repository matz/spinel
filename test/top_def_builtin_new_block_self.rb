# A block of Array.new or Hash.new in a top-level method keeps the
# method's self, whatever object the method runs on.
class Receiver; end

class Builder
  def initialize(&blk)
    @made = 0
    instance_exec(&blk)
  end
  attr_reader :made
  def mark = @made += 1
end

def fill(n)
  @value = n
  Array.new(2) { |i| @value + i }
end

def count_into(n)
  @total = 0
  Array.new(n) { @total += 1 }
  @total
end

def cache(n)
  @seed = n
  h = Hash.new { |hh, k| hh[k] = k * @seed }
  [h[3], h[4]]
end

def nested(n)
  @base = n
  Array.new(2) { |i| Array.new(2) { |j| @base * 10 + i + j } }
end

def build_one
  @outer = :kept
  b = Builder.new { mark; mark }
  [b.made, @outer]
end

def main_only
  @only = 4
  Array.new(1) { @only }
end

box = Receiver.new
p fill(1), box.__send__(:fill, 2)
p @value, box.instance_variable_get(:@value)
p count_into(2), box.__send__(:count_into, 3)
p @total, box.instance_variable_get(:@total)
p cache(2), box.__send__(:cache, 5)
p @seed, box.instance_variable_get(:@seed)
p nested(1), box.__send__(:nested, 2)
p build_one, box.__send__(:build_one)
p box.instance_variable_get(:@outer)
p main_only
r = [fill(3), box.__send__(:fill, 4)]
p r
