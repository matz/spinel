# A bare call of a top-level def in an instance_exec or instance_eval
# block on a builtin value reaches the def through Object.
def twice(v) = v * 2
def who = self.class
def size = 99
def helper(x) = twice(x) + 1
p "free".instance_exec(9, &proc { |a| twice(a) })
p "free".instance_exec { twice(3) }
p 5.instance_exec(9) { |a| twice(a) }
p "free".instance_eval { twice(4) }
p [1, 2].instance_exec(5) { |a| helper(a) + length }
p "ab".instance_exec { size }
p "ab".instance_exec { who }
p 1.5.instance_eval { [twice(self), self.floor] }
class Foo; end
p Foo.new.instance_exec(9) { |a| twice(a) }
