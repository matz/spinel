# A class first opened under a condition that does not run and opened again
# after it: the method the conditional body defines is not made.
if ARGV.size > 0
  class Foo
    def count = 1
  end
end
class Foo; end
p((Foo.new.count rescue $!.class))
if ARGV.size == 0
  class Bar
    def hi = :bar
  end
end
class Bar
  def other = 2
end
p Bar.new.hi, Bar.new.other
x = (if ARGV.size > 0 then class Baz; def z = 3; end end)
class Baz; end
p x, (Baz.new.z rescue $!.class)
if ARGV.size > 0
  module Mo
    def self.f = 1
  end
end
module Mo; end
p((Mo.f rescue $!.class))
