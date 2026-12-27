# A small class held by value: its initialize calls Object's methods, which take self boxed.
class Object
  def tag = "object #{self.class}"
  def twice(x) = "#{x} #{self.class}"
  def parts; yield self.class; yield 2; end
end
class V
  attr_reader :a
  def initialize(a)
    @a = a
    parts { |x| puts x }
    puts tag, self.tag
    puts twice(3), self.twice(4)
  end
end
p V.new(1).a + V.new(2).a
