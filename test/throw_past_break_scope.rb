# A throw leaves the calls between it and its catch, and the ones that a
# block's `break` could end keep an entry on a stack of fixed size. The throw
# left those entries behind, and after a thousand of them a program raised
# SystemStackError.
class Each
  def give(x, &block) = block.call(x)
end

$each = [Each.new, 1]

def through(limit)
  $each[0].give(1) do |x|
    $each[0].give(2) do |y|
      r = yield y
      break r if r == limit
      r
    end
  end
end

last = nil
3000.times { |i| last = catch(:done) { through(99) { |x| throw :done, x + i } } }
p last

# through an ensure on the way
ensured = 0
3000.times do |i|
  last = catch(:done) do
    through(99) do |x|
      begin
        throw :done, x + i
      ensure
        ensured += 1
      end
    end
  end
end
p last, ensured

# the scopes outside of the catch stay: their break still finds them
def outer
  $each[0].give(5) do |x|
    r = catch(:inner) { through(99) { |y| throw :inner, x + y } }
    break [:broke, r] if r == 7
    :not_reached
  end
end
p outer

# in a Fiber, which has stacks of its own
fiber = Fiber.new do
  2000.times { |i| last = catch(:done) { through(99) { |x| Fiber.yield if i == 1000; throw :done, x * i } } }
  last
end
fiber.resume
2000.times { catch(:done) { through(99) { |x| throw :done, x } } }
p fiber.resume
p through(2) { |x| x }
