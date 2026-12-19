# spinel: int64
# A local that holds a Bignum or nil, written nil where the write's value
# is used, holds nil. The value form of the write promoted the nil to the
# Bignum 0, so `!` of it answered false.

def choose(n)
  x = (if n == 0
    value = nil
  elsif n == 1
    value = 0
    value = 18446744073709551616
  end)
end
p !choose(0), !choose(1), !choose(2)
p choose(0), choose(1), choose(2)

def loud(n)
  y = (if n == 0
    w = puts("nil from puts")
  else
    w = 0
    w = 18446744073709551616
  end)
  [y, w]
end
p loud(0), loud(1)
