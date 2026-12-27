# A send of a writer with a block on a boxed receiver, where one class
# defines the writer as a method that yields and another has an
# attribute of the name: the method takes the block, the attribute
# ignores it.
class A
  attr_reader :log
  def size=(v)
    @log = [v, yield]
  end
end
class B
  attr_accessor :size
end
[A.new, B.new].each do |t|
  t.public_send(:size=, 7) { 8 }
  p(t.is_a?(A) ? t.log : t.size)
  r = t.public_send(:size=, 9) { 10 }
  p r
  p(t.is_a?(A) ? t.log : t.size)
end
