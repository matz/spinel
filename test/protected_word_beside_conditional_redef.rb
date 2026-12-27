# A protected word on a method a later def under a condition may redefine:
# a call from outside the class raises for the protected version, one
# from an instance of the class (or a subclass) runs it.
class C
  def b = 2
  def c = 3
end
o = C.new
class C
  protected :b
  def b = [1, 2] if ARGV.size > 99
  private :c
  def peek(x) = x.b
end
class D < C
  def peek2(x) = x.b
end
begin
  p o.b
rescue NoMethodError => e
  p e.name
  puts e.message
end
p((o.c rescue :private))
p C.new.peek(o)
p D.new.peek2(o)
p o.respond_to?(:b)
