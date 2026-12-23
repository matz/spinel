# Widen the value for @n while keeping the result of the assignment.
@n = 1 << 80
p [(@n += 1), (@n = 2)]
p @n
p((@n = (p :rhs; -7)) + 1)
p @n

def store_number
  p (@n = 3)
  p @n
end
store_number
p (@n = 2).equal?(2)
x = (@n = 1)
p x.times.to_a
p 1.equal?(x)
p (@n = ARGV.empty? ? nil : 4)
p @n
begin
  p [(@n += (p :right; 1)), (@n = 3)]
rescue => e
  p e.class
end
p @n

@n = 1 << 80
@n *= (@n = nil; GC.start; 2)
p @n
begin
  @n -= (ARGV.empty? ? nil : 1)
rescue => e
  p e.class
end
p @n
