# A missing key on a mixed receiver is evaluated once. KeyError keeps
# the original hash and the key that missed.
def why
  yield
rescue KeyError => e
  [e.key, e.receiver]
end

h = { "a" => 1, "b" => "x" }
i = { 1 => 2 }
v = [h, 3].first
w = [i, h].first
p why { v.fetch("no") }
p why { v.fetch(:no) }
p why { w.fetch(7) }
p why { w.fetch(1) }
names = %w[x y z]
syms = %i[x y z]
mixed = [1, "q", :r, nil]
p why { v.fetch(names.shift) }
p why { v.fetch(syms.shift) }
p why { v.fetch(mixed.shift) }
p names, syms, mixed
p v.fetch(names.shift, names.shift), names

key = +"missing"
begin
  v.fetch(key)
rescue KeyError => e
  p e.key.equal?(key), e.receiver.equal?(v)
end

class Nested
  def inspect
    raise KeyError.new("inner", receiver: :mine)
  rescue KeyError => e
    e.receiver.inspect
  end
end
[v, h].each do |x|
  x.fetch(Nested.new)
rescue KeyError => e
  p e.message, e.receiver.equal?(x)
end
