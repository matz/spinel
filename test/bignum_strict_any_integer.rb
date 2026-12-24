# spinel: int64
b = 2**70
p((5.pow(b, 7) rescue $!.class))
p((3.pow(b, 10**30) rescue $!.class))
x = 0
1.step(10, b) { |i| x += i } rescue p $!.class
p x
