# A method name from define_method may hold a double quote or a backslash.
# A send of such a name on a value of more than one class writes the name
# into the C string literal of the NoMethodError message, which the
# generated C must escape.
class A
  define_method(:"t_\"or\"_x") { |*a| a.size }
end

class B
  define_method(:"t_\"or\"_x") { |*a| __method__ }
  define_method(:"b_\\s") { 2 }
end

objs = [A.new, B.new]
objs.each { |o| p o.public_send(:"t_\"or\"_x") }
objs.each { |o| p o.send(:"t_\"or\"_x", 1) }
objs.each { |o| p o.__send__(:"t_\"or\"_x", 1, 2) }
objs.each { |o| p o.respond_to?(:"b_\\s") }
p objs.map { |o| o.public_send(:"b_\\s") rescue $!.class }

begin
  objs.each { |o| o.public_send(:"n_\"o\"_x") }
rescue NoMethodError => e
  p e.message, e.name
end

begin
  objs.each { |o| o.public_send(:"n_\\x", 1) }
rescue NoMethodError => e
  p e.message, e.name, e.args
end

# ...and on a receiver of one class, whose NoMethodError message the gate writes
class C
end

begin
  C.new.send(:"z\"9")
rescue NoMethodError => e
  p e.message
end
begin
  5.send(:"z\"9")
rescue NoMethodError => e
  p e.message
end
begin
  nil.send(:"z\"9")
rescue NoMethodError => e
  p e.message
end
begin
  nil.public_send(:"z\"9")
rescue NoMethodError => e
  p e.message
end
begin
  C.new.send(:"z\\9", 1)
rescue NoMethodError => e
  p e.message
end

# a long name is written out whole, and a receiver that may be nil tests nil
# with the name in its message as well
begin
  C.new.send(:"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"bbbbbbbbbbbbbbbbbbbb")
rescue NoMethodError => e
  p e.message
end

def pick(f) = f ? C.new : nil

x = pick(ARGV.empty?)
begin
  x.send(:"z\"9")
rescue NoMethodError => e
  p e.message
end
begin
  x.send(:"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"bbbbbbbbbbbbbbbbbbbb")
rescue NoMethodError => e
  p e.message
end
y = pick(!ARGV.empty?)
begin
  y.send(:"z\"9")
rescue NoMethodError => e
  p e.message
end
