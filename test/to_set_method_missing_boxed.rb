# A to_set that method_missing answers, on a value whose class the run gives.
class Miss
  def method_missing(n, *a, &b) = b ? b.call(n) : [n, a]
  def respond_to_missing?(*) = true
end
class Below < Miss
end
class Walks
  include Enumerable
  def each = yield 1
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(*) = true
end
class Own
  def to_set = 5
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(*) = true
end
class Plain
end

def show(r) = p(r.is_a?(Set) ? r.to_a : r)

[Miss.new, Below.new, Walks.new, Own.new, [1, 1], { a: 1 }, 1..2, Plain.new, 3].each do |x|
  show x.to_set
rescue NoMethodError => e
  puts e.message
end
x = [Miss.new, [1, 2]][0]
p x.to_set { |n| n.to_s }
p x&.to_set
y = [Miss.new, nil][1]
p y&.to_set
show [Miss.new, [1, 2]][1].to_set { |n| n + 1 }
p Miss.new.to_set
