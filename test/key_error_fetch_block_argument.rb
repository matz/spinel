# With a nil block argument the exception keeps the hash that received
# the call, including when the hash holds a different kind of value.
h = { "a" => 1, "b" => "x" }
i = { 1 => 2 }
v = [h, 3].first
none = [nil, proc { |k| k }].first
twice = [proc { |k| [k, k] }, nil].first
p v.fetch("missing", &twice), h.fetch("missing", &twice)
p h.fetch("missing", :default, &none)

fz = { "a" => [1] }.freeze
f = [{ "a" => 1 }, fz, 3][1]
begin
  f.fetch("x", &none)
rescue KeyError => e
  p e.receiver.equal?(fz), e.receiver.frozen?
end
begin
  v.fetch("new", &none)
rescue KeyError => e
  p e.receiver.equal?(v)
  e.receiver["new"] = 2
  retry if v.key?("new")
end
p v
def fetch_or(h, k, &b) = h.fetch(k, &b)
[v, i, f].each do |x|
  fetch_or(x, :q)
rescue KeyError => e
  p e.receiver.equal?(x)
end
[v, i, f].each do |x|
  begin
    x.fetch_values(:q, &none)
  rescue KeyError => e
    p e.receiver.equal?(x)
  end
  x.fetch_values(:q)
rescue KeyError => e
  p e.receiver.equal?(x)
end
