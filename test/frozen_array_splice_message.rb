# A splice into a frozen Array (`a[r] = v`, `a[s, n] = v`) raises the
# FrozenError CRuby does, its message naming the Array: "can't modify
# frozen Array: [1, 2, 3]". The splice's check gave the message without
# the receiver.
def t
  yield
rescue => e
  p [e.class, e.message]
end
a = [1, 2, 3].freeze
t { a[0..1] = 9 }
t { a[0, 1] = [7, 8] }
t { a[1..] = [] }
f = [1.5, 2.5].freeze
t { f[0..0] = 3.5 }
t { f[0, 1] = [1.0] }
s = %w[x y z].freeze
t { s[1..2] = "q" }
t { s[0, 2] = ["a"] }
pa = [1, "a", :b].freeze
t { pa[0..1] = nil }
t { pa[1, 1] = [2, 3] }
def splice_in(arr, r, v) = (arr[r] = v)
t { splice_in([4, 5, 6].freeze, 0..1, 0) }
nested = [[1, 2].freeze]
t { nested[0][0..0] = 5 }
