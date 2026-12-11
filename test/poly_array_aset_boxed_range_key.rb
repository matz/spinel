# `b[r] = v` where the receiver and the Range are both held boxed: the
# splice over the Range's span, as a typed one makes it. The boxed store
# took only an Integer index and raised "no implicit conversion of Range
# into Integer".
xs = [[1, 2, 3, 4, 5], "x", 1..2, 1..2.5, 0...-2.5, [1.0, 2.0, 3.0], %w[a b c], 3.., ..1]
[2, 3, 4, 7, 8].each do |ri|
  [0, 5, 6].each do |bi|
    b = xs[bi].dup
    r = xs[ri]
    begin
      x = (b[r] = 0)
      p [x, b]
      b = xs[bi].dup
      b[r] = ["q", 9]
      p b
      b = xs[bi].dup
      b[r] = []
      p b
    rescue => e
      p [e.class, e.message]
    end
  end
end
s = +"hello"; r = xs[2]; s[r] = "Z"; p s
h = {}; k = xs[2]; h[k] = 1; p h
def put(a, k, v) = (a[k] = v)
c = [1, 2, 3, 4]
put(c, xs[2], [7, 7, 7])
put(c, 0, 9)
p c
