# a program's own enum_for or to_enum on a receiver read out of an Array
# runs as written for map and the selecting names
class CustomEnum
  def enum_for(name) = [9]
end
class Al
  def mine(name) = [8]
  alias to_enum mine
end
b1 = [CustomEnum.new, 0][0]
b1.enum_for(:select).each { |x| p x }
b1.enum_for(:map).each { |x| p x }
b2 = [Al.new, 0][0]
b2.to_enum(:reject).each { |x| p x }
