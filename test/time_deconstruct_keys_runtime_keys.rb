# Time#deconstruct_keys with keys that are not written out as Symbols: an
# Array in a local (empty or not), nil in a local, a parenthesized Array,
# and an element that is a Symbol read from a local.
t = Time.new(2022, 10, 5, 13, 30, 0, "+00:00")
p t.deconstruct_keys([:year])
j = [:year]
p t.deconstruct_keys(j)
k = []
p t.deconstruct_keys(k)
m = [:sec, :nope, :month, "day"]
p t.deconstruct_keys(m)
n = nil
p t.deconstruct_keys(n).keys
p t.deconstruct_keys((n; [:hour, :min]))
s = :yday
p t.deconstruct_keys([s, :wday])
begin
  t.deconstruct_keys(1)
rescue TypeError => e
  p e.message
end
def time_keys(tm, ks) = tm.deconstruct_keys(ks)
p time_keys(t, [:zone, :dst])
h = t.deconstruct_keys(j)
p h[:year]
p h.size
