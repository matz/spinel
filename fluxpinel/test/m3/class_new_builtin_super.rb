# Class.new takes a builtin superclass that a class statement takes
q = Class.new(Queue).new
q << 1
p q.pop, q.class.superclass
p Class.new(Fiber).new { 3 }.resume
p Class.new(Mutex).new.synchronize { 5 }
p Class.new(SizedQueue).new(2).max
p Class.new(Enumerator).new { |y| y << 1; y << 2 }.to_a
Counted = Class.new(Queue) do
  attr_reader :count
  def initialize
    super
    @count = 0
  end
  def push(x)
    @count += 1
    super
  end
end
c = Counted.new
c.push(4)
p c.count, c.pop, c.class, c.is_a?(Queue)
row = Class.new(Struct).new(:a)
p row.new(1).a, row.superclass.superclass
p Class.new(Thread).superclass, Class.new(Range).name, Class.new(Integer).ancestors.include?(Comparable)
[Class, Object.new.singleton_class, String.singleton_class, Comparable, 1].each do |k|
  Class.new(k)
rescue TypeError => e
  puts e.message
end
begin
  class Below < Class; end
rescue TypeError => e
  puts e.message
end
