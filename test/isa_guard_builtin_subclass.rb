# Under `x.is_a?(String)`, `case x when String` or `raise unless x.is_a?(String)`, and for Array and Hash,
# x may be an instance of a subclass: the subclass's own methods answer.
class Tag < String
  def size = 99
  def upcase = "own"
  def +(o) = "plus"
  def [](i) = "at#{i}"
  def each_char = "chars"
end
class Ar < Array
  def size = 98
  def first = :own
  def map = :mapped
  def [](i) = :at
  def <<(x) = :push
end
class Ha < Hash
  def size = 97
  def [](k) = :hat
  def key?(k) = :kq
  def each = :each
end
def s1(x) = x.is_a?(String) ? x.size : -1
def s2(x) = x.is_a?(String) ? [x.upcase, x + "b", x[0]] : -1
def s3(x)
  case x
  when String then x.size
  when Array then x.size
  when Hash then x.size
  else -1
  end
end
def s4(x)
  return -1 unless x.is_a?(String)
  x.size
end
def s5(x) = x.is_a?(String) && x.size
def s6(x) = x.kind_of?(Array) ? [x.size, x.first, x.map { |v| v }, x[0], x << 1] : -1
def s7(x) = x.is_a?(Hash) ? [x.size, x[1], x.key?(1)] : -1
def s8(x) = String === x ? x.size : -1
def s9(x) = x.instance_of?(String) ? x.size : -1
def s10(x)
  unless x.is_a?(Array)
    return -1
  end
  n = x.size
  n + 1
end
def s11(x)
  if !x.is_a?(Hash) then -1 else x.size end
end
def s12(x)
  case x
  in String then x.size
  in Array then x.size
  in Hash then x.size
  else -1
  end
end
def s13(x)
  x.is_a?(String) and return x.size
  -1
end
def s14(x) = (x.is_a?(String) || x.is_a?(Array)) ? x.size : -1
def s15(x) = x.is_a?(String) ? [1].map { x.size } : -1
h = Ha.new; h.store(1, 2)
vals = [Tag.new("ab"), "abc", 5, Ar.new([1, 2]), [1, 2, 3], h, { 1 => 2 }, nil]
vals.each_with_index do |v, i|
  p [i, s1(v), s3(v), s4(v), s5(v), s8(v), s9(v), s10(v), s11(v), s13(v), s14(v), s15(v)]
  p [i, s2(v), s7(v)]
  p [i, s6(v)]
  p [i, s12(v)]
end
