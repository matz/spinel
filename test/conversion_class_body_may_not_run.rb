# An implied to_ary or to_proc of an object of a class whose body may not
# have run calls the class's own method where its def ran, and makes no
# conversion where it did not.

class Base
  def self.inherited(k) = nil
end

if ARGV.size < 5
  class Hooked < Base
    def to_ary = [1, 2]
    def to_proc = proc { |x| x * 10 }
  end

  class Talks
    puts "Talks body"
    def to_ary = [3, 4]
    def to_proc = proc { |x| x + 100 }
  end

  class MayRaise
    raise "not raised" if ARGV.size > 5
    def to_ary = [5, 6]
  end

  class Watched
    def self.method_added(m) = puts("added #{m}")
    def to_ary = [7, 8]
  end
end

begin
  if ARGV.size < 5
    class Skipped
      raise "skipped the defs"
      def to_ary = [9, 10]
      def to_proc = proc { |x| x }
    end
  end
rescue => e
  puts e.message
end

a, b = Hooked.new
p [a, b]
a, b = Talks.new
p [a, b]
a, b = MayRaise.new
p [a, b]
a, b = Watched.new
p [a, b]
a, b = Skipped.new
p [a.class, b]

[Hooked.new, Talks.new, Skipped.new, 1].each do |o|
  c, d = o
  p [c.class, d]
end

x, (y, z) = 0, Talks.new
p [x, y, z]
[[Hooked.new]].each { |((m, n))| p [m, n] }

p [1, 2].map(&Hooked.new)
p [1, 2].map(&Talks.new)
begin
  [1].map(&Skipped.new)
rescue TypeError => e
  p e
end

class Pre; end
pre = Pre.new
c, d = pre
p [c.class, d]
reopen = -> { class Pre; def to_ary = [11, 12]; end }
c, d = pre
p [c.class, d]
reopen.call
c, d = pre
p [c, d]
