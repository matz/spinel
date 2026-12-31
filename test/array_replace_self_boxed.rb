# spinel: gc-stress
def grown
  a = Array.new(1) { 9 }
  a.push(821, nil)
  a -= [10]
  p a.replace(a)
  a.shift
  other = a
  p a.replace(other).equal?(a)
  p a
end
grown

def replace_self(a)
  p a.replace(a)
  a.freeze
  a.replace(a)
rescue FrozenError => e
  p e.class
end

replace_self([1, nil, "b"])
replace_self([:a, :b])

i = [1, 2].freeze
f = [1.0, 2.0].freeze
s = ["a", "b"].freeze
begin
  i.replace(i)
rescue FrozenError => e
  p e.class
end
begin
  f.replace(f)
rescue FrozenError => e
  p e.class
end
begin
  s.replace(s)
rescue FrozenError => e
  p e.class
end
