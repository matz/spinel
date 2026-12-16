l = [1, "a", 3]
[[0, 2], [1], [-1], [5]].each do |a|
  p l.slice(*a)
end
[[], [0, 1, 2]].each do |a|
  begin
    p l.slice(*a)
  rescue ArgumentError => e
    puts e.message
  end
end
def f(x, *r) = x.slice(*r)
p f(l, 0, 2)
p f(l, 2)
n = [1, 2, 3]
s = ["x", "y"]
[[0], [1, 1]].each { |a| p n.slice(*a); p s.slice(*a); p "hey".slice(*a) }
