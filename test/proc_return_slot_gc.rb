# A Proc's boxed result is freed once its caller drops it or is done with it:
# the slot it is returned through is a GC root and held it until the next call.
def produce(flag)
  result = Array.new(250_000, 1)
  flag ? result : "empty"
end

def freed(label)
  GC.start
  puts "#{label} #{(GC.stat[:bytes] || 0) < 1_000_000 ? "freed" : "held"}"
end

def dropped(callback)
  callback.call(true)
  nil
end

def stored(callback)
  value = callback.call(true)
  value.size
end

def returned(callback) = callback.call(true)

def yielded
  yield true
  nil
end

def raised(callback)
  outer = lambda do |flag|
    callback.call(flag)
    raise "after"
  end
  outer.call(true)
rescue => e
  e.message
end

def thrown(callback)
  catch(:done) do
    callback.call(true)
    throw :done, 3
  end
end

def broken(callback)
  [1, 2].each do |x|
    callback.call(true)
    break x
  end
end

maker = ->(flag) { produce(flag) }
dropped(maker)
freed "dropped"
p stored(maker)
freed "stored"
p returned(maker).size
freed "returned"
yielded(&maker)
freed "yielded"
nested = ->(flag) { maker.call(flag); maker.call(flag) }
dropped(nested)
freed "nested"
p raised(maker)
freed "raised"
p thrown(maker)
freed "thrown"
p broken(maker)
freed "broken"
p Fiber.new { maker.call(true); 4 }.resume
freed "fiber"
p Thread.new { maker.call(true); 5 }.value
freed "thread"

# A dropped yield that spreads its arguments.
def spread(*args)
  yield(*args)
  nil
end

def forwarded(&block) = spread(1, 2, &block)
forwarded { |a, b| p [a, b] }
pair = ->(x, y) { p [x, y] }
spread(3, 4, &pair)
spread(true, &maker)
freed "spread"

# A value in use outlives the slot.
def strings(n) = n > 9 ? "many" : Array.new(n) { |i| "s#{i}" }
def churn = Array.new(200) { |i| "c#{i}" * 3 }.size

def kept(callback)
  value = callback.call(3)
  @value = callback.call(4)
  churn
  GC.start
  churn
  [value, @value, returned_strings(callback), [callback.call(1), strings(2)]]
end

def returned_strings(callback)
  return callback.call(2) if churn > 1
  nil
end

p kept(->(n) { strings(n) })
