# a program class's own enum_for or to_enum, stored in a local and then
# walked with a block, runs that method
class C
  def enum_for(name) = [9]
  def to_enum(name) = [8]
end
e = C.new.enum_for(:map)
e.each { |x| p x }
f = C.new.to_enum(:select)
f.each { |x| p x }

# an Array literal's to_enum and enum_for are the builtin ones
g = [3, 4].to_enum(:map)
p g.each { |x| x * 2 }
h = [3, 4].enum_for(:select)
p h.each { |x| x > 3 }
