# spinel: int64
v = [3, 2**70, 2.5]
v[1].step(v[1] + 4, 2) { |x| p x }
v[1].step(v[1] - 4, -2) { |x| p x }
v[1].step(to: v[1] + 4, by: 2) { |x| p x }
v[0].step(v[1], 2**69) { |x| p x }
p v[1].step(v[1] + 4, 2).to_a
p(v[1].step(v[1] + 6, 2) { |n| break n if n > v[1] })
v[2].step(3.5, 0.5) { |x| p x }
