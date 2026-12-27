# A builtin's Method taken on a container, unbound and bound to a container of
# another element type, or of another class where a module owns the method:
# the wrapper takes the value it is bound to.
p [1].method(:first).unbind.bind(["a"]).call
p [1].method(:map).unbind.bind(["a"]).call { |z| z + "b" }
p [1].method(:sum).unbind.bind_call([2.5])
p({a: 1}.method(:keys).unbind.bind({"b" => 2}).call)
u = [1].method(:last).unbind
p u.bind([1]).call, u.bind(["z"]).call, u.bind([:s, nil]).call, u.bind([[1]]).call
p u.owner

# a write reaches the value bound
a = ["a"]
[1].method(:push).unbind.bind(a).call("b")
[1].method(:concat).unbind.bind(a).call(["c"])
p a
h = {"b" => 2}
{a: 1}.method(:store).unbind.bind(h).call("c", 3)
p h
b = [3, 1]
m = b.method(:<<)
m.unbind.bind(["x"]).call("y")
m.call(5)
p b

# Enumerable's own bind to any class that includes it
p [1].method(:inject).unbind.bind({a: 1}).call { |z| z }
p [1].method(:group_by).unbind.bind(1..2).call { |z| z }
p [1].method(:each_slice).unbind.bind([5].each).call(1).to_a
x = [1].each
p x.method(:map).unbind.bind([5]).call { |z| z + 1 }

begin
  [1].method(:first).unbind.bind({a: 1})
rescue TypeError => e
  p e.message
end
