# Module#=== taken as a Method of a class or a module, a builtin one a path
# names too (IO::WaitWritable), whose Method was nil.
module Wrap; include IO::WaitWritable; end
class W; include Wrap; end
class E2 < StandardError; end
def t; yield; rescue NoMethodError, NotImplementedError => e; puts "#{e.class}: #{e.message}"; end
t { p IO::WaitReadable.method(:===).call(W.new) }
t { p IO::WaitWritable.method(:===).call(W.new) }
t { m = IO::WaitWritable.method(:===); p m.call(W.new), m.call(3) }
t { p [W.new, 1].map(&IO::WaitWritable.method(:===)) }
t { p Process::Status.method(:===).call(1) }
t { p File::Stat.method(:===).call(1) }
t { p Errno::ENOENT.method(:===).call(Errno::ENOENT.new) }
t { p IO::WaitWritable.method(:name).call }
t { p Errno::ENOENT.method(:name).call }
t { p File::Stat.method(:name).call }
t { p Process::Status.method(:name).call }
t { p Float::INFINITY.method(:to_s).call }
t { p File::SEPARATOR.method(:size).call }
class A; end
t { p String.method(:===).call("a"), String.method(:===).call(1) }
t { p A.method(:===).call(A.new), A.method(:===).call(3) }
t { p Comparable.method(:===).call(3), Comparable.method(:===).call([]) }
t { p Kernel.method(:===).call(3) }
t { p [1, "a", nil, 2.0].map(&Integer.method(:===)) }
t { p [1, "a", nil, 2.0].select(&Numeric.method(:===)) }
t { p IOError.method(:===).call(1), IOError.method(:===).call(IOError.new) }
m = Integer.method(:===)
p m.name, m.arity, m.owner, m.call(3), m === 3, m.unbind.class
p m
case 3 when m then puts "yes" else puts "no" end
[String, Integer, IO::WaitReadable].each { |k| p k.method(:===).call(4) }
h = { s: String.method(:===), i: Integer.method(:===) }
p h[:s].call("x"), h[:i].call("x")
p Errno::ENOENT.method(:===).call(Errno::ENOENT.new), Errno::ENOENT.method(:===).call(Errno::EACCES.new)
p SystemCallError.method(:===).call(Errno::EACCES.new)
module Mo; end
p A.method(:==).owner, A.method(:==)
p A.method(:===), A.method(:===).owner, A.method(:===).parameters
p Mo.method(:===), IO::WaitReadable.method(:===)
p Integer.method(:name).owner, Integer.method(:==).owner, Integer.method(:name), A.method(:to_s), A.method(:inspect), A.method(:superclass), A.method(:superclass).owner
p A.method(:equal?), A.method(:equal?).owner, A.method(:nil?), A.method(:is_a?).owner, A.method(:ancestors), A.method(:hash)
[A, Mo].each { |k| m = k.method(:==); p m, m.owner; q = k.method(:===); p q, q.owner; p q.arity }
[A, String].each { |k| m = k.method(:name); p m, m.owner }
