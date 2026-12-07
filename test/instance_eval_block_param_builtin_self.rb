# A method of String, Array, Integer, Hash or Object that hands its block on
# to instance_eval / instance_exec runs it on the receiver: self there, and a
# receiverless call to a builtin's method (`size`, `reverse`), are the
# receiver's. The call raised NoMethodError for instance_eval, or NameError
# for the name on main.
class String
  def ev(&b) = instance_eval(&b)
  def ev_self(&b) = self.instance_eval(&b)
  def ex(*a, &b) = instance_exec(*a, &b)
  def twice(&b) = [b.call, b.call]
  def sizes = twice { size }
end
class Array
  def ev(&b) = instance_eval(&b)
  def tw(&b) = b.call
  def firsts = tw { first(2) }
  def mapped = tw { map { |x| x + 1 } }
end
class Integer
  def ev(&b) = instance_eval(&b)
end
class Hash
  def ev(&b) = instance_eval(&b)
end

p "abc".ev { reverse }
p "abc".ev_self { size }
p "abc".ex { upcase }
p "abc".ev { 1 }
p "abc".ev { self.reverse }
p "abc".ev { center(7, "*") }
p "abc".ev { size + 1 }
p "abc".ev { length > 2 ? upcase : downcase }
p "abc".ev { chars.map { |c| c * 2 } }
p "abc".ev { self[0] }
p "abc".ex(2) { |n| self * n }
p "abc".ex(2) { |n| ljust(5, ".") * n }
p "abc".ev { [1, 2].map { |i| i + 1 } }
x = "abc".ev { empty? }
p x
p "abc".ev(&:upcase)

p [1, 2].ev { first }
p [3, 1, 2].ev { sort.first }
p [3, 1, 2].ev { map { |v| v * 2 } }
p [3, 1, 2].ev { include?(3) }
p [3, 1, 2].ev { size }
p [4, 5].ev { append(6); size }

p 5.ev { succ }
p 5.ev { self + 1 }
p 5.ev { even? }
p({ a: 1 }.ev { keys })
p({ a: 1 }.ev { size })

# a block of a method of the reopened class that is called, not rebound,
# keeps the method's own self
p "abcd".sizes
p [1, 2, 3].firsts
p [1, 2, 3].mapped

# the block as a parameter of a top-level method, the receiver another one
def ev_on(o, &b) = o.instance_eval(&b)
p ev_on("abc") { reverse }
p ev_on([1, 2, 3]) { size }
