# A method added to Object that hands its block on to instance_eval
# (ActiveSupport's Object#try) runs it on whatever receives the call: an
# object of the program, a String, an Array, an Integer, a Symbol, a Float,
# nil. A top-level def of a name a builtin answers too is the builtin's on
# such a receiver, and the def's where the block is called as written.
class Object
  def try(&block) = instance_eval(&block)
end
class Foo
  def name = "foo"
  def size = 42
end

p "abc".try { reverse }
p [1, 2].try { size }
p Foo.new.try { name }
p Foo.new.try { size }
p 3.try { to_s }
p nil.try { inspect }
p :sym.try { length }
p 1.5.try { floor }

def helper(x) = x * 2
def size = 99
def ev_on(o, &b) = o.instance_eval(&b)
p ev_on("abc") { helper(3) }
p ev_on("abc") { size }
p ev_on("abcd") { helper(size) }
pr = proc { size }
p pr.call
p ev_on("abcde", &pr)
p ev_on("abc") { [1, 2].map { |v| helper(v) } }
