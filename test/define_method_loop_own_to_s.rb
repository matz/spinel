# A loop of define_method beside a to_s of the program's own that spells the names the same
class Integer
  alias plain_to_s to_s
  def to_s(fmt = nil) = fmt == :padded ? "0" + plain_to_s : plain_to_s
end
class Symbol
  def to_s = name
end
class C
  [1, 2].each { |i| define_method("m#{i}") { i } }
  %i[a b].each { |i| define_method("get_#{i}") { i } }
end
p C.new.m1, C.new.m2, 5.to_s(:padded), C.new.get_a, C.new.get_b
