# A builtin that leaves its block unused, on a value that may also be a
# class with its own method of the name: the block is the class's alone.
class Own
  def self.first(*a, &b) = [:own, a, b ? b.call(1) : nil]
  def self.compact(&b) = [:compact, b.call(2)]
  def self.flatten(*a) = [:flatten, a, yield(3)]
end

def first_of(x)
  x.first { |v| [:block, v] }
end

def first_two(x)
  x.first(2) { |v| [:block, v] }
end

def compact_of(x)
  x.itself.compact { |v| v + 10 }
end

def flatten_of(x)
  x.flatten { |v| v + 10 }
end

[[3, 4, 5], (1..3), { a: 1 }, Own].each do |x|
  p first_of(x)
  p first_two(x)
  p compact_of(x)
end
p flatten_of([[3], [4, [5]]])
p flatten_of({ a: 1 })
p flatten_of(Own)

begin
  first_of(5)
rescue NoMethodError => e
  puts e.message
end
