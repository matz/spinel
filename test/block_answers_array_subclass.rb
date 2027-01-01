# A block whose last call answers an instance of an Array or a Hash subclass, in a
# method that yields and is inlined: `list << x` there was emitted for its effect
# alone, and the C did not compile.
class List < Array
  def add(x) = self << x
end
def answer = yield
def keep(&b) = b.call
list = List.new
puts answer { list << "x" }.inspect
puts answer { list.push("y") }.inspect
puts answer { list.concat(["z"]) }.class
puts keep { list << "w" }.inspect
r = answer { list << "x" }
p r.class, r.equal?(list)
p answer { list.add("k") }.size
p [1].map { |i| list << i.to_s }.first.class
class S < String; end
s = S.new("a")
p answer { s << "b" }
p answer { s << "b" }.class
class H < Hash; end
h = H.new
p answer { h.store(:a, 1) }
p answer { h.merge!({ b: 2 }) }.class
p answer { list.clear }.class
p answer { list.unshift("q") }.class
list = List.new
p answer { list.each { |q| q } }.class
p answer { list.each_with_index { |q, i| q } }.class
p answer { h.each { |k, v| v } }.class
p answer { list.map!(&:to_s) }.class
p answer { next list << "n" if list.empty?; list << "m" }.size
p answer { list.sort! { |a, b| a <=> b } }.class
