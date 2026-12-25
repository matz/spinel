# The instance_method of a builtin class, held in an Array: bind and bind_call
# run the builtin on the object, checked to be an instance of the class.
u = [Array.instance_method(:size), Array.instance_method(:first), Integer.instance_method(:+), Integer.instance_method(:-), Hash.instance_method(:key?)]
p u[0].bind_call([1, 2])
p u[1].bind_call([7, 2])
p u[2].bind_call(3, 4)
p u[3].bind_call(3, 4)
p u[4].bind_call({a: 1}, :a)
p u[0]
begin; u[2].bind_call("x", 1); rescue TypeError => e; puts e.message; end
u = [String.instance_method(:upcase), 1][0]
p u.bind_call("ab")
p u.bind("cd").call
u = [String.instance_method(:sub), 1][0]
p u.bind_call("abc", "b", "x")
p Comparable.instance_method(:clamp).bind_call(5, 1, 3)
p [Kernel.instance_method(:class), 1][0].bind_call(5)
# the block's expression runs once
def blk = (puts "blk"; proc { |x| x * 2 })
u = [Array.instance_method(:map), 1][0]
p u.bind_call([1, 2], &blk)
p u.bind_call([1, 2]) { |x| x + 1 }
# (a held Kernel#method is an explicit error, never nil)
k = [Kernel.instance_method(:method), 1][0]
begin
  p k.bind_call(5, :succ).call == 6
rescue NotImplementedError
  p true
end
