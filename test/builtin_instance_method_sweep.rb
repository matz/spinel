# instance_method on the builtin classes and modules: owner, name, arity,
# bind(...).call and bind_call, with and without a block, and the bind's
# TypeError for an object of another class.
push = Array.instance_method(:push)
p push.owner, push.name, push.arity
a = [1]
push.bind(a).call(2, 3)
p a
push.bind_call(a, 4)
p a

first = Array.instance_method(:first)
p first.owner, first.arity
p first.bind_call([5, 6, 7])
p first.bind([5, 6, 7]).call(2)

upcase = String.instance_method(:upcase)
p upcase.owner, upcase.name, upcase.arity
p upcase.bind_call("abc")
p upcase.bind("xyz").call

center = String.instance_method(:center)
p center.arity
p center.bind_call("ab", 6, "*")

fetch = Hash.instance_method(:fetch)
p fetch.owner, fetch.arity
h = { a: 1 }
p fetch.bind_call(h, :a)
p fetch.bind(h).call(:b, 9)

key = Hash.instance_method(:key?)
p key.owner, key.arity
p key.bind_call({ x: 1 }, :x)

plus = Integer.instance_method(:+)
p plus.owner, plus.name, plus.arity
p plus.bind_call(3, 4)
p plus.bind(10).call(5)

times = Integer.instance_method(:times)
p times.owner, times.arity
out = []
times.bind_call(3) { |i| out << i }
p out

frozen = Kernel.instance_method(:frozen?)
p frozen.owner, frozen.arity
p frozen.bind_call("s")

isa = Kernel.instance_method(:is_a?)
p isa.owner, isa.arity
p isa.bind_call(3, Integer)
p isa.bind([]).call(Hash)

each = Array.instance_method(:each)
seen = []
each.bind_call([8, 9]) { |x| seen << x }
p seen
seen = []
each.bind([10]).call { |x| seen << x }
p seen

begin
  String.instance_method(:upcase).bind(3)
rescue TypeError => e
  p e.message
end
begin
  Array.instance_method(:push).bind_call("s", 1)
rescue TypeError => e
  p e.message
end
begin
  Integer.instance_method(:no_such_method)
rescue NameError => e
  p e.class
end
