# A send with a splat, to a boxed receiver that holds a class, reaches the
# class's name, superclass and ancestors.
class A; def x = 1; end
class B; def z = 1; end
class C1; def q(v = 3) = v; end

def go(k, n, *a) = k.send(n, *a)

name = ["na", "me"].join
p go([A, B][ARGV.size], name)
p go([B, A][ARGV.size], name)
p go([A, B][ARGV.size], ["to", "_s"].join)
p go([A, B][ARGV.size], ["super", "class"].join)
p go([A, B][ARGV.size], ["ances", "tors"].join).first
p go(C1.new, ["q"].join, 7), go(C1.new, ["q"].join)
p go(A.new, ["x"].join)

begin
  go([A, B][ARGV.size], name, 1)
rescue ArgumentError => e
  puts e.message
end
begin
  go([A, B][ARGV.size], ["no", "pe"].join)
rescue NoMethodError => e
  puts e.name
end

# A receiver that is no class takes no arm of these three: NoMethodError, or its method_missing.
class Anything
  def method_missing(n, *a) = [:mm, n, a]
  def respond_to_missing?(*) = true
end
def any_send(k, n, *a) = k.send(n, *a)
read = %w[an cestors].join
[3, "s", :s, nil, Anything.new].each do |v|
  r = any_send([v, A][ARGV.size], read, 1)
  p r
rescue NoMethodError, ArgumentError => e
  p e.class
end
