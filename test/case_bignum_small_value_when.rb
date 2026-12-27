# spinel: int64
# A when label matches a Bignum subject by value.
big = 2**70
v = big - big + 3
z = big - big
def t(x, big)
  case x
  when 0 then :zero
  when 3, 4 then :small
  when big then :big
  else :no
  end
end
p t(v, big), t(z, big), t(big, big), t(big + 1, big), t(big - big + 4, big)
i = ARGV.size + 3
case v
when i then p :var
else p :no
end
r = case z
    when 1..2 then :r
    when 0 then :z
    end
p r
a = (0...300).map { |n| case big - big + n when n then 1 else 0 end }
p a.sum

# a splat label, a class label over a nil, and a Float label
LST = [1, 3, 4]
def g(x)
  case x
  when *LST then :a
  when 1, *[5, 6] then :b
  else :no
  end
end
p g(big), g(big - big + 3), g(big - big + 6)
K = Struct.new(:v)
k = K.new(big)
j = K.new([1].index(7))
[k, j].each do |s|
  case s.v
  when Integer then p :int
  when NilClass then p :nil
  end
end
case j.v
when Numeric then p :num
when Comparable then p :cmp
when nil then p :nil
end
case big - big + 3
when 3.0 then p :f
else p :no
end
