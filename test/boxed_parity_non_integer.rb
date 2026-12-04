# odd? and even? on a boxed value that may be an Integer, a Bignum, a Float,
# an Array, a String or nil: an Integer returns its parity, and the other
# classes raise NoMethodError
x = [1].sum > 0 ? [1] : 2.5
p((x.odd? rescue $!.message))
y = [1].sum > 0 ? 2.5 : [1]
p((y.even? rescue $!.message))
z = [1].sum > 0 ? 2**70 + 1 : "s"
p z.odd?, z.even?
w = [1].sum > 0 ? 4 : nil
p w.even?, w.odd?
v = [1].sum > 0 ? nil : 4
p((v.odd? rescue $!.message))
p({ a: [1], "b" => 2.5, c: 3 }.group_by { |k, u| (u.odd? rescue :nm) })
