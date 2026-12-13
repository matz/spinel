# A == whose result is read as a truth value (a condition, a ternary, p of
# the bool) on a boxed receiver calls the reopened primitive ==, as the
# boxed-result form does.

class Integer; def ==(o) = false; end
class Symbol; def ==(o) = true; end

[1, "s", :a, :b, nil, 2.5].each { |v| p(v == v, v != v, (v == v ? :yes : :no)) }
x = [1, "s"].first
p x == 1, x == 2
if x == 1 then puts "eq" else puts "ne" end
puts "unless" unless x == 1
a = [1, 2, 3]
p a.include?(1), a == [1, 2, 3], a.index(2), { 1 => 2 }[1]
y = ["z", 3].first
p y == "z"
