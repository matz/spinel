# An Enumerator's with_object and each_with_object captured as a Method:
# called without a block they answer an Enumerator of the pairs, with one
# they run it and answer the memo, as the direct calls do.
e = [1, 2, 3].each.method(:with_object).call([])
p e.size
p e.to_a
m = [1, 2].each.method(:with_object)
p m.call([]).to_a
p(m.call([]) { |x, a| a << x * 2 })
p m.arity, m.name
s = [1, 2].each.method(:with_object)
p(s.call(String.new("t")) { |x, a| a << x.to_s })
w = [3, 4].each.method(:each_with_object)
p w.call({}).to_a
p(w.call({}) { |x, h| h[x] = x })
begin
  [1].method(:with_object)
rescue NameError => ex
  p ex.class
end
