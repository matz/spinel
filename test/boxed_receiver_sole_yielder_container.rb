# A method that only one class defines, called with a block on a receiver whose
# class the run tells: the call runs the method with its arguments boxed, so an
# Array or a Hash the method builds of them to yield is one of boxed elements,
# and the block's parameter takes that kind.

class U
  def mapped(a, b = [a].map { |v| v * 3 }) = yield(a, b)
  def wrapped(a, b = [a]) = yield(a, b)
  def table(a, b = { a => a }) = yield(b)
  def floats(a, b = [a].map { |v| v * 1.5 }) = yield(b)
  def strings(a, b = [a.to_s]) = yield(b)
  def local(a)
    b = [a].map { |v| v * 3 }
    yield(b)
  end
  def held(a, &blk) = blk.call([a, a + 1])
  def dotted(a, &blk) = blk.([a])
  def indexed(a, &blk) = blk[{ a => [a] }]
  def twice(a)
    yield([a])
    yield([a, a])
  end
end

# the receiver is `new` of a class value
k = U
k = nil if ARGV.size > 99
p k.new.mapped(4) { |x, z| [x, z] }
p k.new.wrapped(4) { |x, z| [x, z] }

# an element of a mixed Array
u = [U.new, 3][ARGV.size]
p u.mapped(4) { |x, z| [x, z] }
p u.table(4) { |z| z }
p u.floats(4) { |z| z }
p u.strings(4) { |z| z }
p u.local(4) { |z| z }
p u.held(4) { |z| z.sum }
p u.dotted(4) { |z| z }
p u.indexed(4) { |z| z }
p u.twice(4) { |z| p z.map { |v| v + 1 } }

# the same on a receiver of a known class
p U.new.mapped(4) { |x, z| [x, z] }
p U.new.local(4) { |z| z.first + 1 }
