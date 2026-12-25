# A pin reads a local the same pattern bound before it (`in [n, ^n]`). It read
# the value the local had ahead of the match.
def t(v)
  case v
  in [n, ^n] then "pair #{n}"
  in {a:, b: ^a} then "same #{a}"
  in [Integer => x, [y, ^x]] then "nest #{x} #{y}"
  in [String => s, *, ^s] then "ends #{s}"
  else :no
  end
end
p t([1, 1]), t([1, 2]), t({a: 1, b: 1}), t({a: 1, b: 2}), t([1, [2, 1]]), t([1, [2, 3]]), t(["a", 3, "a"]), t(["a", 3, "b"])
case [1, 1]
in [n, ^n] then p n
end
r = (case [1, 2]
in [m, ^m] then true
else false
end)
p r
p(([5, 5] in [q, ^q]))
p(([5, 6] in [q, ^q]))
case {name: "x", v: "x"}
in {name:, v: ^name} then p name
end
n = 9
case [1, 1]
in [n, ^n] then p n
end
case [[1, 2], [1, 3]]
in [[a, _], [^a, b]] then p [a, b]
end
def msg
  yield
rescue NoMatchingPatternError => x
  p [x.class, x.message]
end
msg { case [1, 2]; in [a, ^a] then 1; end }
msg { [1, 2] => [b, ^b] }
msg { {k: 1, v: 2} => {k:, v: ^k} }
[3, 3] => [c, ^c]
p c
p(([1, 2] in [d, ^(d + 1)]), ([1, 3] in [f, ^(f + 1)]))
p(([1, 5, 6, 6, 2] in [*, g, ^g, *]))
p g
p(([1, 5, 6, 7, 2] in [*, g2, ^g2, *]))
case {a: [1, 2], b: 2}
in {a: [_, w], b: ^w} then p w
end
case [2, 4, 8, 2]
in [i, *mid, ^i] then p i, mid
end
S = Struct.new(:l, :r)
case S.new(4, 4)
in [l, ^l] then p l
end
case S.new("q", "q")
in {l:, r: ^l} then p l
end
case [1.5, 1.5]
in [Float => fl, ^fl] then p fl
end
case [[1, 2], [1, 2]]
in [arr, ^arr] then p arr
end
case [:a, "a", :a]
in [Symbol => y, String, ^y] then p y
end
n = 7
case [1, 7]
in [^n, n] then p [:no, n]
in [_, ^n] then p [:outer, n]
end
r = [[1, 1], [1, 2], [nil, nil], ["z", "z"]].map do |pr|
  case pr
  in [u, ^u] then [:eq, u]
  in [u, o] then [:ne, u, o]
  end
end
p r
z = 0
pr = -> { z }
case [6, 6]
in [z, ^z] then p z, pr.call
end
case [5, 1..9]
in [q, h] then p q, h
end
def t(v)
  case v
  in Array[a, ^a] then [:arr, a]
  in Hash[k:, v: ^k] then [:hash, k]
  in Array[Integer => a, *, ^a] then [:ends, a]
  in Hash[k: Integer => q, w: {z: ^q}] then [:deep, q]
  else :no
  end
end
p t([1, 1]), t([1, 2]), t({k: 1, v: 1}), t({k: 1, v: 2}), t([3, 4, 3]), t({k: 5, w: {z: 5}})
case [7, 7]
in Array[a, ^a] then p a
end
case {k: 1, v: 1}
in Hash[k:, v: ^k] then p k
end
case {k: 1, v: 2}
in Hash[k:, v: ^k] then p k
in Hash[k: Integer => m, v:] then p [m, v]
end
case {k: 1, v: 1}
in String[k:, v: ^k] then p 1
in Hash(k: Integer => n, v: ^n) then p [:n, n]
end
p(({k: 2, v: 2} in Hash[k:, v: ^k]), ([1, 1] in String[g, ^g]))
