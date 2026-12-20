# A call at the root of a constant path runs once for a read, a write and a
# class-method call, and twice for defined? when the path above it names a
# class (the check and the read), as CRuby does; a path that names a class is
# a static value in Spinel, which dropped the call under it.
module Outer
  VALUE = 1
  module Inner
    DEEP = 2
    OTHER = [1]
    def self.hi = "hi"
  end
end

def own(tag)
  puts "called #{tag}"
  Outer
end

p own(1)::VALUE
p own(2)::Inner
p own(3)::Inner::DEEP
p own(4)::Inner::OTHER
p own(5)::Inner::DEEP.succ
p own(6)::Inner.hi
x = own(7)::Inner
p x

own(8)::A = 5
own(9)::Inner::B = 6
own(10)::Inner::C ||= 7
p [Outer::A, Outer::Inner::B, Outer::Inner::C]

p defined?(own(11)::VALUE)
p defined?(own(12)::NOPE)
p defined?(own(13)::Inner)
p defined?(own(14)::Inner::DEEP)
p defined?(own(15)::Inner::NOPE)
p defined?(own(16)::NOPE::X)

$n = 0
def ret(v)
  $n += 1
  v
end

p defined?(ret(5)::Inner::VALUE), $n
p defined?(ret(nil)::Inner::VALUE), $n
p defined?(ret(Outer)::Inner::VALUE), $n

module Outer
  module Inner
    ABSENT = 1 if ARGV.length > 0
  end
end

def boom(v)
  $n += 1
  raise "boom" if v
  Outer
end

$n = 0
p defined?(ret(Outer)::Inner::ABSENT), $n
p defined?(boom(true)::Inner::DEEP), $n
p defined?(boom(false)::Inner::DEEP), $n
