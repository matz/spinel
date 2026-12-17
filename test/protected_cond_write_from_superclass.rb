# `o.slot ||= v` / `&&=` in a superclass's method, where slot is a subclass's
# protected method and self is an instance of it: the read is open, on a
# receiver of one class or of more than one type.
class Base
  def change(o) = (o.slot ||= 9)
  def change2(o) = (o.slot &&= 9)
end
class R < Base
  protected
  def slot = 1
end
class N < Base
  protected
  def slot = nil
end
class A < Base
  protected attr_reader :slot
  def initialize = @slot = 2
end
class Q < Base
  def slot = 5
end
class Other
  def poke(o) = (o.slot ||= 9)
end
w = R.new
w = "s" if ARGV.size > 99
p R.new.change(w)
p R.new.change(R.new)
p R.new.change2(R.new) rescue p $!.class
p N.new.change(N.new) rescue p $!.class
p N.new.change2(N.new)
p A.new.change(A.new)
p Q.new.change(Q.new)
p R.new.change(R.new)
begin
  Other.new.poke(R.new)
rescue NoMethodError => e
  puts e.message
end
