# a block of two parameters on combination, permutation and their repeated
# forms over an Array subclass spreads each tuple, in a call and through send
class Row < Array
  def pairs = combination(2) { |a, b| print a, b, " " }
  def walk(name) = public_send(name, 2) { |a, b| print a, b, " " }
end

x = Row.new([1, 2, 3])
p x.pairs.class
%i[combination permutation repeated_combination repeated_permutation].each do |name|
  p x.walk(name).class
  p x.public_send(name, 2) { |a, *r| print a, r, " " }.class
end
x.combination(2) { |a, b = 9| print a, b, " " }
puts
