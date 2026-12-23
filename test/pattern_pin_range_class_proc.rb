# A pinned Range, class or Proc matches by its ===, as it does in `when`.
h = {name: '2.6', at: Time.new(2018, 12, 25)}
r = case h
in {at: ^(Time.new(2010)..Time.new(2020))} then true
else false
end
p r
lo = Time.new(2010); hi = Time.new(2020)
rg = lo..hi
p((h in {at: ^rg}))
case Time.new(2018)
in ^rg then p :in
end
case Time.new(2018)
when rg then p :when
end
p rg === Time.new(2018), rg === h[:at]
z = {n: 5, s: "m"}
p((z in {n: ^(1..9)}), (z in {n: ^(6..9)}), (z in {s: ^("a".."z")}))
k = Integer
p((5 in ^k), ("s" in ^k), ([1, 2..3] in [_, ^(2..3)]))
even = ->(v) { v.even? }
p((4 in ^even), (3 in ^even))
rg = 1..5
p((3 in ^rg), (9 in ^rg), (3.5 in ^rg), (nil in ^rg), ("s" in ^rg))
fr = 1.0..2.0
p((1.5 in ^fr), (1 in ^fr))
sr = "a".."f"
p(("c" in ^sr), ("z" in ^sr), (:c in ^sr))
er = (1..)
p((100 in ^er), ([0, 100] in [_, ^er]))
