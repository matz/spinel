# `rescue => TARGET` assigns the exception to any assignable target, not
# only a local: an instance, class or global variable, an attribute writer
# or an index, before the clause's body runs. An empty body still answers nil.

class Box
  attr_accessor :err

  def run
    raise "boom"
  rescue => @err
    @err.message
  end

  def last = @err
end

b = Box.new
puts b.run
puts b.last.class

o = Box.new
begin
  raise ArgumentError, "attr"
rescue => o.err
end
puts o.err.message

h = {}
begin
  raise KeyError, "idx"
rescue => h[:e]
end
puts h[:e].class

class Counter
  @@last = nil

  def self.go
    raise TypeError, "cvar"
  rescue => @@last
    @@last.message
  end
end
puts Counter.go

begin
  raise ArgumentError, "gvar"
rescue => $rescued
end
puts $rescued.message

v = begin
  raise "x"
rescue => @top
end
p v
puts @top.message

def pick
  yield
rescue ZeroDivisionError => @z
  "z:#{@z.message}"
rescue => @o
  "o:#{@o.message}"
end
puts pick { 1 / 0 }
puts pick { raise "other" }

class Maybe
  def go(n)
    raise IndexError, "n=#{n}" if n > 0
    "ok"
  rescue => @e
    "rescued"
  end

  def seen = defined?(@e)
  def e = @e
end
m = Maybe.new
puts m.go(0)
p m.seen
puts m.go(2)
p m.seen
puts m.e.message

# a safe-navigation writer is skipped on a nil receiver, as CRuby does
nobody = nil
begin
  raise "skipped"
rescue => nobody&.err
  puts "safe-nav body"
end
p nobody
