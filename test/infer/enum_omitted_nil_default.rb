# find and max_by without their optional argument: the copy's ifnone.call
# and no-false arms are decided away, so find answers the element's own
# type and max_by calls no __no_false.
#: (Array[Integer] a, Integer t) -> Integer
def first_above(a, t)
  r = a.find { |x| x > t }
  r.nil? ? -1 : r
end

#: (Array[Float] s) -> Float
def top(s)
  m = s.max_by { |x| -x }
  m.nil? ? 0.0 : m
end

puts first_above([3, 9, 4, 12], 5)
puts top([0.5, 2.5])
