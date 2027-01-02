# warn(uplevel:) in the block a fetch or a delete of an untyped value runs for a missing key
$stderr = $stdout

H = { a: 1 }
S = Hash[*H.flat_map { |k, v| [k, v] }]
def code(s) = S.fetch(s) { warn "old", uplevel: 3; 2 }
p code(:a)
p code(:b)

VALUES = [{ a: 1 }, [5], ENV]
def levels(i, k)
  VALUES[i].fetch(k) do
    warn "zero", uplevel: 0
    warn "one", uplevel: 1
    warn "two", uplevel: 2
    warn "three", uplevel: 3
    warn "four", uplevel: 4
    7
  end
end
def outer(i, k)
  levels(i, k)
end
p outer(0, :a)
p outer(0, :z)
p outer(1, 0)
p outer(1, 9)
p outer(2, "SPINEL_NO_SUCH_VARIABLE")

def typed(k) = [1, 2].fetch(k) { |i| warn "typed", uplevel: 3; i }
p typed(1)
p typed(6)
def env(k) = ENV.fetch(k) { |i| warn "env", uplevel: 3; i }
p env("SPINEL_NO_SUCH_VARIABLE")

def drop(v, k) = v.delete(k) { warn "drop", uplevel: 3; 0 }
p drop([1, 2], 1)
p drop([1, 2], 3)
def drop_key(h, k) = h.delete(k) { warn "drop key", uplevel: 3; 0 }
p drop_key({ a: 1 }, :a)
p drop_key({ a: 1 }, :b)

def level_at_run_time(k, n) = S.fetch(k) { warn "run time", uplevel: n; n }
p level_at_run_time(:a, 3)
[0, 1, 2, 3].each { |n| p level_at_run_time(:b, n) }
