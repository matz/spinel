# The block of Struct.new and Data.define runs where the new class is
# assigned through a chained assignment or used as a value.
x = lk = Struct.new(:a) do
  puts "struct body"
  def hi = a * 2
end
p x.members, x.new(2).hi, lk.equal?(x)

y = (dk = Data.define(:b) do
  puts "data body"
end)
p y.members, dk.equal?(y)

X = xk = Struct.new(:d) do
  puts "const body"
end
p X.members, xk.equal?(X)
