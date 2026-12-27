class A
  include Comparable
  def to_ary = [1]
  def <=>(o) = (puts "asked"; nil)
end
p [1] == A.new
