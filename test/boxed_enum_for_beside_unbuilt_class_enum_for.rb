# enum_for and to_enum on a boxed Array or Hash where a class of the program
# that nothing constructs defines its own: the builtin's Enumerator.
boxed = [[1, 2, 3], 0][0]
p boxed.enum_for(:filter).to_a
p boxed.to_enum(:map).with_index { |x, i| x * i }
p boxed.enum_for.to_a
h = [{ a: 1 }, 0][0]
p h.to_enum(:select).to_a
class Other
  def enum_for(x)
  end
  def to_enum(x)
  end
end
