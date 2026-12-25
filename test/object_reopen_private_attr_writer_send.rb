# A private attr_writer of the reopened Object, written `private attr_writer
# :pw`, is a writer of every object: a send reaches it, by a literal name or
# one the run gives, and a call with a receiver raises NoMethodError.
class Object
  private attr_writer :pw
  private attr_accessor :pa
  def pwv = [@pw, @pa]
end
class A; end
def nm(d) = (ARGV[0] || d).to_sym
a = A.new
a.__send__(nm("pw="), 8)
a.send(:pa=, 3)
p a.pwv
p a.send(:pa)
b = A.new
b.send(:pw=, :lit)
p b.pwv
begin
  a.pw = 1
rescue NoMethodError => e
  p e.message
end
o = Object.new
o.send(:pw=, "s")
p o.pwv
