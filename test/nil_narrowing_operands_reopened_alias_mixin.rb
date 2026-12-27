# ... and so does one that takes the operator from a module its other name includes.
module Times
  def *(other) = 5
end
N = NilClass
class N
  include Times
end

def pick(i) = i > 5 ? i : nil

def scaled(i)
  k = pick(i)
  r = k * 3
  puts(k.nil? ? "nil" : "int")
  p r
  k
end

[9, 1].each { |i| p scaled(i) }
