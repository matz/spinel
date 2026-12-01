# A bare Kernel function called in a block that instance_eval or instance_exec runs on another class is Kernel's
# where that class has no method of the name, whichever method the block's lexical class defines: inference types
# the call and emission renders it by the same self, the block's receiver, as CRuby answers it. The receiver's own
# method of the name still wins over the lexical class's.
class Inner; end
class Third
  def format(*a) = :third
  def p(*a) = :third_p
end
class Outer
  def format(*a) = 42
  def sprintf(*a) = 43
  def sleep(*a) = 44
  def caller(*a) = 45
  def catch(*a) = 46
  def p(*a) = 47
  def puts(*a) = 48
  def require(*a) = 49

  def evaled
    s = Inner.new.instance_eval { format("%s", "ok") }
    $stdout.puts s.upcase
    $stdout.puts s.length
  end

  def execed
    s = Inner.new.instance_exec("a", 5) { |x, n| sprintf("%s%03d", x, n) }
    $stdout.puts s.upcase
  end

  def nested
    s = Third.new.instance_eval { Inner.new.instance_eval { format("<%s>", "n") } }
    $stdout.puts s.size
  end

  def tail
    Inner.new.instance_eval { sleep(0) }
  end

  def two
    r = Inner.new.instance_eval { [format("%s", "a"), sprintf("%s", "b")] }
    $stdout.puts r.inspect
  end

  def stack
    r = Inner.new.instance_eval { caller }
    $stdout.puts r.class
    $stdout.puts Inner.new.instance_eval { catch(:t) { throw :t, 5 } }
  end

  def printed
    r = Inner.new.instance_eval { p(1) }
    $stdout.puts r + 1
    r = Inner.new.instance_eval { puts("hi") }
    $stdout.puts r.inspect
  end

  def thrown(f)
    y = Inner.new.instance_eval { catch(:t) { throw :t if f; 3 } }
    $stdout.puts y.inspect
    z = Inner.new.instance_eval { catch(:t) { throw :t, nil if f; 4.5 } }
    $stdout.puts z.inspect
  end

  def nil_printed(v)
    x = Inner.new.instance_eval { p(v) }
    $stdout.puts x.inspect
  end

  def loaded
    $stdout.puts Inner.new.instance_eval { require("set") }.inspect
  end

  def own
    $stdout.puts Third.new.instance_eval { format("%s", "x") }.inspect
    $stdout.puts Third.new.instance_eval { p(1) }.inspect
  end

  def self.format(*a) = 0
  def self.sprintf(*a) = 0
  def self.go = Inner.new.instance_eval { sprintf("%03d", 7) }
end

o = Outer.new
o.evaled
o.execed
o.nested
$stdout.puts o.tail
o.two
o.stack
o.printed
o.own
o.thrown(false)
o.thrown(true)
o.nil_printed(nil)
o.nil_printed(5)
o.loaded
$stdout.puts Outer.go.upcase
