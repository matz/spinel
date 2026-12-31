def take(*xs)
  GC.start
  [xs, yield]
end

def change(a)
  a.clear
  GC.start
  proc { :called }
end

[0, 1, 8, 9, 24].each do |n|
  a = Array.new(n) { |i| i.to_s }
  p take(*a, &change(a))
end

class List
  def to_a = [:converted]
end

def via_yield(a)
  yield(*a)
end

p via_yield(List.new) { |x| x }
p via_yield([:a, :b]) { |x, y| [x, y] }
p take(*nil) { :empty }
p via_yield([Hash.ruby2_keywords_hash({k: 1})]) { |**kw| kw }
