# An attribute, visibility or alias word in an iterator's block in a class
# body that surely runs no time, or after a statement that surely leaves
# the block, makes nothing.
class C
  def a = 1
  0.times { attr_reader :yy }
  0.times { private :a }
  [1].each { break; attr_accessor :zz }
  0.times { alias b a }
  1.times { attr_reader :ww }
  def initialize = @ww = 3
end
c = C.new
p c.respond_to?(:yy), c.respond_to?(:zz), c.respond_to?(:b)
p c.a, c.ww
