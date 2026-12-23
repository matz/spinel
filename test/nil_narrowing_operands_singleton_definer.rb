# A singleton method made in `class << NilClass` defines `*` on nil: `k * 3`
# returns, and k is still nil after it.
class << NilClass
  def star = define_method(:*) { |other| 5 }
end
NilClass.star

def pick(i) = i > 5 ? i : nil

def scaled(i)
  k = pick(i)
  r = k * 3
  p r
  k
end

p scaled(9), scaled(1)
