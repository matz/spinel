class UcbPage < Array
end
class UcbBox
  def initialize; @v = [0]; end
  def v = @v
  def set(a); @v = a; end
end
b = UcbBox.new
Thread.new(UcbPage.new([1])) { |a| b.set(a) }.join
puts b.v.class
