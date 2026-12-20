# A local that holds a Bignum, written nil (or an Integer that may be
# nil) where the write's value is read, holds and answers nil.
def choose(n)
  x = (if n == 0
    value = nil
  elsif n == 1
    value = 0
    value = 18446744073709551616
  end)
end
p choose(0), choose(1), choose(2)
p !choose(0), !choose(1), !choose(2)

def maybe(n)
  value = 18446744073709551616
  y = (value = (n > 5 ? 3 : nil))
  [y, value]
end
p maybe(1), maybe(9)

def quiet(n)
  value = 18446744073709551616
  y = (value = (n > 5 ? 3 : nil))
  y = (value = nil) if n == 0
  value
end
p quiet(0), quiet(1), quiet(9)
