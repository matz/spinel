# Object#dup's super runs the class's initialize_copy when no boxed dup is in the program.
class Object; def dup = super; end
class K
  attr_reader :a
  def initialize(a) = @a = a
  def initialize_copy(o)
    puts "copy"
    @a = o.a + 10
  end
end
p K.new(1).dup.a
f = K.new(2).freeze
d = f.dup
p d.frozen?, d.a
class J < K; end
p J.new(3).dup.a
