# Kernel#Array calls a to_ary that takes only optional parameters with none,
# as CRuby's does; one that needs an argument is CRuby's ArgumentError.
class Opt
  def to_ary(x = 1); [x]; end
end
class Req
  def to_ary(x); [x]; end
end
class OptA
  def to_a(x = 2, *rest); [x, rest.size]; end
end
def through(o)
  Array(o)
end
p Array(Opt.new)
p through(Opt.new)
p Array(OptA.new)
p through(OptA.new)
[-> { Array(Req.new) }, -> { through(Req.new) }].each do |f|
  begin
    p f.call
  rescue ArgumentError => e
    puts "#{e.class}: #{e.message}"
  end
end
a, b = Opt.new
p [a, b]
x, *y = Opt.new
p [x, y]
k = Opt.new
c, d = k
p [c, d]
def apart(o)
  e, f = o
  [e, f]
end
p apart(Opt.new)
