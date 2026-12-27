class A
  include Comparable
  def to_ary = [1]
  def <=>() = 0
end
begin
  p [1] == A.new
rescue ArgumentError => e
  puts e.message
end
