# A loop over a constant Hash of Arrays that defines methods is refused where the
# program writes the constant again through its class: the method keeps the Array
# the block was given.
class Kept
  T = { a: [1] }.freeze
  T.each { |name, value| define_method(name) { value } }
end
Kept::T &&= { a: [2] }.freeze
p Kept.new.a
