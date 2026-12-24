module Pretty
  def inspect = "pretty"
  def to_s = "PRETTY"
end
class C
  include Pretty
  def inspect = super
  def to_s = super
end
p C.new
puts C.new
