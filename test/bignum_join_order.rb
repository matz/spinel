# spinel: int64
# The type of a value that is an Integer, nil or a Bignum does not depend on
# the order the program gives them in. With the Bignum first it was untyped,
# and `* 4` on the Integer raised RangeError.
def small_first(n)
  return 2 ** 62 if n == 1
  return nil if n == 0
  2 ** 70
end

def big_first(n)
  return 2 ** 70 if n == 2
  return nil if n == 0
  2 ** 62
end

def nil_first(n)
  return nil if n == 0
  return 2 ** 70 if n == 2
  2 ** 62
end

[:small_first, :big_first, :nil_first].each do |name|
  v = case name
      when :small_first then small_first(1)
      when :big_first then big_first(1)
      else nil_first(1)
      end
  p v * 4
end
p big_first(0), big_first(0).to_a, big_first(0).to_r, big_first(0).to_i, big_first(0) == 0
p nil_first(0).is_a?(Integer), nil_first(2) + 1
begin
  nil_first(0) + 1
rescue NoMethodError => e
  puts e.message
end
