# In a program with no Array or Hash subclass and no Struct, `k[..]` on a
# Class value holding Array or Hash itself builds an Array of the arguments
# or a Hash of them, whether the value sits in a top-level instance
# variable, an object's instance variable, a parameter or an Array element.
# Any other value keeps its own `[]`.
@a = Array
@h = Hash
p @a.new(2)
p @h[[[1, 2]]]
p @a[1, 2]
p @a[]
p @h[1, 2, 3, 4]
k = [Array][0]
p k[1, 2]

def make(k) = k[1, 2]
p make(Array)
p make(Hash)

class Builder
  def initialize(cls) = @cls = cls
  def build = @cls[3, 1, 2]
  def sorted = @cls[3, 1, 2].sort
end
p Builder.new(Array).build
p Builder.new(Array).sorted
begin
  Builder.new(Hash).build
rescue ArgumentError => e
  p e.class
end

[Array, [5, 6], {1 => :x}, "str"].each { |v| p v[1] }

$n = 0
def bump = ($n += 1)
@k = Array
p @k[bump, bump]
p $n
@k = [7, 8, 9]
p @k[2]
@k = Hash
p @k[[[:a, 1], [:b]]]
