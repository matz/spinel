# method and instance_method find the methods a package binds natively
# (StringIO#read, StringScanner#scan), with the binding's arity and the
# class as owner; a binding named like a Kernel function (StringIO#print)
# is the object's own method, not Kernel's
require "stringio"
require "strscan"
io = StringIO.new("abc")
m = io.method(:read)
p m.call(2), m.arity, m.owner, m.name
s = StringScanner.new("test")
ms = s.method(:scan)
p ms.call(/te/), ms.arity, ms.owner
p io.method(:pos).call
u = m.unbind
p u.class, u.bind(StringIO.new("xyz")).call(1)
um = StringIO.instance_method(:read)
p um.class, um.arity, um.owner, um.bind_call(StringIO.new("hello"), 3)
p StringScanner.instance_method(:scan).bind_call(StringScanner.new("test"), /t/)
begin; StringIO.new("a").method(:nope); rescue NameError => e; p e.message; end
class MyIO < StringIO
  def shout = read.upcase
end
x = MyIO.new("hey")
p x.method(:read).call(2), x.method(:shout).call
b = [StringIO.new("boxed"), "s"][rand(1)]
p b.method(:read).call(3)
out = StringIO.new
%w[a b].each(&out.method(:print))
out.method(:puts).call("c")
p out.string
