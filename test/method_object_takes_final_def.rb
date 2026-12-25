class Object; def w = :first; end
x = [3, "s"]
class Object; def w = :second; end
r5 = x.map { |e| e.method(:w).call }
class Object; def w = :third; end
p r5
