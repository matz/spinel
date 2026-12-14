# The boxed switch selects the handle's reopening before passing the block.
class IO
  def visit
    yield 11
  end

  def transform(n)
    yield n + 1
  end

  def invoke(&block)
    block.call(10)
  end
end

class Other
  def visit
    yield 42
  end
end

[STDOUT, Other.new].each { |obj| p obj.visit { |n| n + 1 } }
io = [STDOUT, 1][0]
p io.transform(4) { |n| n * 2 }
p io.invoke { |n| n * 3 }
begin
  io.visit
rescue LocalJumpError
  puts "no block"
end
