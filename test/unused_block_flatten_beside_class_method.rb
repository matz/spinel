# flatten leaves a block handed on to it unused; a class method of the
# same name takes it.
class Own
  def self.flatten(*a, &b) = [:own, a, b ? b.call(4) : nil]
end

def flatten_of(x, &b) = x.flatten(&b)

def answer
  p yield
rescue NoMethodError => e
  puts e.message
end

[[3, [4, [5]]], { a: [1] }, 7, Own].each do |x|
  answer { flatten_of(x) }
  answer { flatten_of(x) { |n| n } }
end
