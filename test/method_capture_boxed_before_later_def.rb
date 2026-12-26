# A Method made of a boxed receiver before the def of its name runs raises
# NameError, as on a receiver of a known class; once the def has run it binds.
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
class P; def a = 1; end
class Q < P; end
v = Box.new(Q.new).v
begin
  v.method(:d)
  puts "no error"
rescue NameError => e
  puts e.message
end
w = [Q.new, "s"][ARGV.size]
begin
  w.public_method(:d)
  puts "no error"
rescue NameError => e
  puts e.message
end
class P; def d = 5; end
p v.method(:d).call
p w.public_method(:d).call
p w.method(:a).call
