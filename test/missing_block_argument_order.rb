def side(value)
  p value
  value
end

def statement(&block)
  block.call(side(1), side(2))
  puts :unreachable
end

def value(&block)
  result = block.(side(3), side(4) / 0)
  result
end

def tail(&block)
  block.call(*side([5, 6]), last: side(7))
end

def guarded(&block)
  block&.call(side(8))
end

begin
  statement
rescue NoMethodError => e
  p e.name, e.args, e.receiver
end
begin
  p value
rescue => e
  p e.class
end
begin
  p tail
rescue NoMethodError => e
  p e.name, e.args
end
p guarded
p guarded { |v| v + 1 }
