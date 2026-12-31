# each_with_object(*a) with no block is an Enumerator over the receiver and the list's one element.
def array(*a) = [3, 1, 2].each_with_object(*a)
def range(*a) = (1..3).each_with_object(*a)
def hash(*a) = { 1 => 2, 3 => 4 }.each_with_object(*a)
def strings(*a) = %w[a b].each_with_object(*a)
def enum(*a) = [3, 1].each.with_object(*a)

p array([])
p array([]).size
p array(:memo).to_a
p array([]).each { |x, m| m << x }
p range([]).to_a
p range([]).each { |x, m| m << x * 2 }
p hash([]).to_a
p hash([]).each { |(k, v), m| m << k + v }
p strings(+"").each { |x, m| m << x }
p enum([]).to_a
p enum([]).each { |x, m| m << x }

# the memo is the object given
memo = []
p array(memo).each { |x, m| m << x }.equal?(memo)
p memo

# any other count raises
[[], [1, 2]].each do |a|
  array(*a)
rescue ArgumentError => e
  puts e.message
end

# a block handed on, given or not
def pass(t, *a, &b) = t.each_with_object(*a, &b)
p pass([3, 1], []).to_a
p(pass([3, 1], []) { |x, m| m << x })
[[3, 1], 1..2, { 1 => 2 }, [4].each].each do |t|
  p pass(t, []).to_a
  p(pass(t, []) { |x, m| m << x })
end
