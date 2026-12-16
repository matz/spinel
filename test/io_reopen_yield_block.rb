# The reopening supplies the block's arguments, even for an iterator
# normally yielding lines. The caller owns captures and nonlocal exits.
class IO
  def each
    yield 4
    yield 6
  end

  def visit(x = self)
    yield x
  end
end

total = 0
STDOUT.each { |i| total += i }
p total
p STDOUT.visit { |io| io.closed? }
p STDOUT.visit(12, &:to_s)

def forward(&block)
  STDOUT.visit(7, &block)
end

def leave
  STDOUT.each { |i| return i + 1 }
  :missed
end

p forward { |n| n * 3 }
p leave
p STDOUT.each { |i| break i * 2 }
begin
  STDOUT.visit
rescue LocalJumpError
  puts "no block"
end
