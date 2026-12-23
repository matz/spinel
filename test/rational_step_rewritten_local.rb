# spinel: int64
y = 3r / 2
y += 0
r = []
0.step(6, y) { |i| r << i }
p r
@s = 3r / 2
@s ||= 5
p 0.step(6, @s).to_a
