class A
  def to_int = (p :int; 2)
end
p Array.new(A.new) { |i| i }
class A
  def to_ary = (p :ary; [8,9])
end
p Array.new(A.new) { |i| i }
class A
  def to_ary = (p :ary2; [1,2])
end
p Array.new(A.new) { |i| i }
