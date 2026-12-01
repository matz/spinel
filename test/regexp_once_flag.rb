# An interpolated Regexp with the o flag is interpolated and built the first
# time it runs, and is the same Regexp after, as CRuby's once flag does.
def re(i) = /#{i}/o
p re(0)
p re(1)
pr = proc { |i| /x#{i}/o }
p pr.call(5), pr.call(6)
$n = 0
def bump = ($n += 1)
3.times { /#{bump}/o }
p $n
a = []
3.times { |i| a << /#{i}/o }
p a.map(&:source), a[0].equal?(a[2])
p (/#{"y"}/ =~ "xy")
