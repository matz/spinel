# Integer#[] on a Bignum reads a bit field that may be wider than a word:
# a range or a length past 64 bits, an endless range, a negative start or
# length (CRuby's int_aref2: shift by start, mask to len bits).
x = 2**70 + 5
y = -(2**70) - 3
p x[2..], (-x)[2..], x[1, 70], x[0, 3], x[0...70], x[68..69]
p x[-2, 4], x[-2..3], x[5..2], x[4..4], x[4...4]
p y[0, 72], y[60..], y[1, 0], y[100, 3], y[0, -1], y[3, -2]
# a narrow field stays an Integer you can count with
a = x[0, 8] + 1
p a, a * 2, a == 6, x[0, 4].times.to_a, [1, 2, 3, 4, 5, 6][x[0, 3]]
puts "v=#{x[2..]}"
p x[66, 8].to_s(2)
def lo(n) = n[0, 64]
p lo(x), lo(2**64 + 7)
# a width known only at run time
k = [70, 1][0]
p x[0, k], x[0, k - 69].times.to_a
# a receiver known only at run time
z = [x, 1, "s"][0]
p z[2..], z[0, 70], z[-1, 3], z[0, -1]
w = [y, 2][0]
p w[0, 72], w[1..3]
p((x[..3] rescue $!.class), x[..-1], (2**70)[..3])
# a beginless range on a receiver known only at run time
q = [2**70 + 182, 1][0]
s = [182, 1][0]
p q[..-1], q[..0], s[..-1], s[..0], (q[..1] rescue $!.class)
# a narrow field at a negative start
p x[-3, 8], y[-3, 8], (-x)[3, 8]
# a Range whose ends are known only at run time
n = 2**66 + 8
off = n[0, [8, 1][0]]
p n[off..], n[..([2, 1][0])], n[off..(off + 2)]
