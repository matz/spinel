# A define_method of the program's own, here unrelated to the body, leaves a
# visibility word of a rescued body in force.
module M
  def self.define_method = 1
end
class Other
  def define_method(a) = a
end
class K
  def x = :old
  private :x
  raise "q"
rescue => e
  p e.message
end
begin
  p K.new.x
rescue NoMethodError
  puts "x private"
end

class N
  def self.define_method(n, &b) = n
  def y = :old
  private :y
  raise "r"
rescue => e
  p e.message
end
begin
  p N.new.y
rescue NoMethodError
  puts "y private"
end
