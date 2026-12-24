# Method#box on a Method a local holds boxed (it may be nil): nil, and
# NoMethodError for a value that is not a Method.
def dbl(n) = n * 2

m = method(:dbl)
m = nil if ARGV.size > 99
p m.clone.box
p m.box

v = [method(:dbl), 5][ARGV.size + 1]
begin
  v.box
rescue NoMethodError => e
  p e.message
end
