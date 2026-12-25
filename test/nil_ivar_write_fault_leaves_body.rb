# spinel: gc-stress
# A write through a nil ivar is rescued by the frame it is written under: a
# store at the end of a protected body stays ahead of the frame's pop, one
# after the body stays behind it. The suite builds at -O1, where gcc leaves
# the stores there; gc-stress-test builds at -O2.
class Point
  attr_accessor :x
  def initialize = (@x = 0)
end

class Holder
  def fill = (@pt = Point.new)
  def write(v) = (@pt.x = v)

  # the store follows the body: the body's rescue is gone, the caller's takes it
  def arm_returns(v, w)
    begin
      @k = v * w
    rescue NoMethodError
      puts "wrong rescue"
      return 9
    end
    @pt.x = @k
    1
  end

  def arm_retries(v, w)
    @tries = 0
    begin
      @k = v * w
    rescue NoMethodError
      puts "wrong retry"
      retry if (@tries += 1) < 2
      return 9
    end
    @pt.x = @k
    1
  end

  def in_else(v, w)
    begin
      @k = v * w
    rescue NoMethodError
      puts "wrong rescue in else"
      2
    else
      @pt.x = @k
      3
    end
  end
end

def last_statement(h)
  begin
    h.write(1)
  rescue NoMethodError
    puts "last statement"
  end
end

def method_rescue(h)
  h.write(2)
rescue NoMethodError
  puts "method rescue"
end

def returned(h)
  begin
    h.write(3)
    return "not raised"
  rescue NoMethodError
    puts "return"
  end
  "returned"
end

def ensured(h)
  begin
    h.write(4)
  ensure
    puts "ensure"
  end
rescue NoMethodError
  puts "past the ensure"
end

h = Holder.new
last_statement(h)
h.write(5) rescue puts "modifier"
method_rescue(h)
puts returned(h)
ensured(h)

2.times do |i|
  begin
    h.write(i)
    next
  rescue NoMethodError
    puts "next #{i}"
  end
end

i = 0
while i < 2
  i += 1
  begin
    h.write(i)
    break
  rescue NoMethodError
    puts "break #{i}"
  end
end

h.fill
h.write(6)
puts "filled"

empty = Holder.new
[[1, 1], [5, 2]].each do |v, w|
  begin
    p empty.arm_returns(v, w)
  rescue NoMethodError
    puts "outer return"
  end
  begin
    p empty.arm_retries(v, w)
  rescue NoMethodError
    puts "outer retry"
  end
  begin
    p empty.in_else(v, w)
  rescue NoMethodError
    puts "outer else"
  end
end

# A store that follows the faulting one in the same body is not done ahead of
# it, and one before it is done: the rescue sees what Ruby's order leaves
class Pair
  attr_accessor :x, :y
  def initialize = (@x = 0; @y = 0)
end

class Orderer
  def fill = (@pt = Pair.new; self)

  def store_after(v, w)
    begin
      @pt.x = w
      $seen = v
    rescue NoMethodError
      puts "after #{$seen}"
    end
    0
  end

  def store_between(v, w)
    t = 0
    begin
      t = v * w
      @pt.y = v; @pt.x = w
      $seen = t
    rescue NoMethodError
      puts "between #{t} #{$seen}"
    end
    t
  end

  def local_after(v)
    s = "first"
    begin
      s = "before"
      @pt.x = v
      s = "after"
    rescue NoMethodError
      puts "local #{s}"
    end
    s
  end

  def put(v) = (@pt.x = v)

  # the caller's store stays after the call that faults
  def after_call(v)
    begin
      put(v)
      $seen = v
    rescue NoMethodError
      puts "call #{$seen}"
    end
    0
  end
end

[Orderer.new, Orderer.new.fill].each do |o|
  [[1, 2], [4, 3]].each do |v, w|
    $seen = 0
    p o.store_after(v, w), $seen
    $seen = 0
    p o.store_between(v, w), $seen
    p o.local_after(v)
    $seen = 0
    p o.after_call(v), $seen
  end
end
