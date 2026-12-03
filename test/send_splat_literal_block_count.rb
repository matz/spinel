# count through a splat with a literal block, on a boxed receiver (an
# Array, a String or a Struct): the empty splat runs the block, and a value
# in the splat is counted (CRuby leaves the block unused beside it).
U = Struct.new(:name)
def f(o, m, *a, &b) = o.__send__(m, *a) { |x| b.call(x) }
p f(["att1", "b"], :count) { |x| x.start_with?("att") }
p f(U.new("z"), :each) { |x| x }

def g(o, *a) = o.count(*a) { |x| x == "b" }
p g(["a", "b", "b"])
p g(U.new("b"))
p g([[1], "b"])
p g("abcb", "b")
p g([1, 2, 2], 2)
