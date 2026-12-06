# A call from outside that a visibility edit by a name the run gives closes,
# on an object whose class has a method_missing, goes to method_missing with
# its arguments and block, as CRuby's dispatch has it; a method declared
# private that an edit opens is called, and a class without a
# method_missing raises NoMethodError.
class Ghost
  def self.hide(n) = private(n)
  def self.open(n) = public(n)
  def greet(who) = "hi #{who}"
  def count = 3
  def each_pair = yield(1, 2)
  def closed = "closed"
  private :closed
  def method_missing(name, *args, &blk)
    blk ? "mm #{name} #{args.inspect} with block" : "mm #{name} #{args.inspect}"
  end
  def respond_to_missing?(name, include_private = false) = true
end
class Kid < Ghost; end
class Plain
  def self.hide(n) = private(n)
  def greet(who) = "plain #{who}"
end
names = [:greet, "count", :each_pair, :closed]
g = Ghost.new
k = Kid.new
p g.greet("a"), g.count
Ghost.hide(names[0])
p g.greet("b"), k.greet("c")
p [g, Plain.new].map { |o| o.greet("d") }
Plain.hide(names[0])
begin
  Plain.new.greet("e")
rescue NoMethodError => e
  puts e.message
end
Ghost.hide(names[1])
p g.count
p g.send(:count)
Ghost.hide(names[2])
p g.each_pair { |a, b| a + b }
p g.closed
Ghost.open(names[3])
p g.closed
