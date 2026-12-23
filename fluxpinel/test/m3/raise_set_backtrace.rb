# A raise calls the set_backtrace of the exception's class
def caught
  yield
rescue Exception => e
  e
end

class Noted < RuntimeError
  attr_reader :noted

  def set_backtrace(bt)
    super
    (@noted ||= []) << bt
  end
end

def fail_here
  raise Noted, "boom"
end

e = caught { fail_here }
p e.message, e.noted.size, e.noted[0].class, e.noted[0] == e.backtrace
p e.backtrace[0][/\d+:in .*/]

# the exception as an object, and a second raise of it
n = Noted.new("object")
p caught { raise n }.equal?(n), n.noted.size
first = n.backtrace
p caught { raise n }.noted.size, n.backtrace == first
p caught { raise Noted }.noted.size

# a backtrace set ahead of the raise stays
n = Noted.new("set")
n.set_backtrace(["a:1"])
p caught { raise n }.backtrace, n.noted

# a subclass, a module, a singleton method, and an ensure on the way
class Below < Noted; end
p caught { raise Below, "b" }.noted.size
module Loud
  def set_backtrace(bt)
    puts "loud"
    super
  end
end
class Mixed < StandardError
  prepend Loud
end
p caught { begin; raise Mixed, "m"; ensure; puts "ensure"; end }.backtrace.class
n = StandardError.new("s")
def n.set_backtrace(bt) = super(["own:1"])
p caught { raise n }.backtrace

# an error in set_backtrace is dropped
class Broken < StandardError
  def set_backtrace(bt) = raise(ArgumentError, "in set_backtrace")
end
p caught { raise Broken, "x" }

# frozen, a builtin class, a cause
p caught { raise Noted.new("f").freeze }.class
p caught { raise "plain" }.backtrace.class
e = caught { begin; raise "in"; rescue; raise Noted, "out"; end }
p e.cause, e.noted.size
e = caught { raise Noted, "c", cause: KeyError.new("given") }
p e.cause, e.noted.size

# set_backtrace is called where backtrace answers nil, private or not
class Kept < StandardError
  def set_backtrace(bt)
    (@calls ||= []) << bt
    @bt = bt
  end
  def backtrace = @bt
  def calls = @calls.size
end
k = Kept.new("k")
k.set_backtrace(["k:1", "k:2"])
p caught { raise k }.backtrace, k.calls
k = Kept.new("fresh")
caught { raise k }
p k.calls, k.backtrace[0][/\d+:in .*/]
caught { raise k }
p k.calls

class Fixed < StandardError
  private def backtrace = (puts("backtrace"); ["f:1"])
  def set_backtrace(bt) = puts("not called")
end
p caught { raise Fixed }.class
class Unreadable < StandardError
  def backtrace = raise(TypeError, "in backtrace")
  def set_backtrace(bt) = puts("not called")
end
p caught { raise Unreadable, "u" }.message

# backtrace_locations are those of the raise, also after super with other
# lines, and inside the method
class Seen < StandardError
  def set_backtrace(bt)
    puts backtrace_locations&.size.class
    super(["x:1"])
  end
end
def fail_seen = raise(Seen, "s")
e = caught { fail_seen }
p e.backtrace, e.backtrace_locations.map(&:lineno)
p caught { raise e }.backtrace_locations.map(&:lineno)
class Through < StandardError
  def set_backtrace(bt) = super
end
p caught { raise Through }.backtrace_locations.size
p caught { raise Through, "t", ["x:1"] }.backtrace_locations
p Thread.new { caught { raise Through }.backtrace_locations.size }.value

# a cause given to the raise stays over a raise inside the methods that
# make the exception and take its trace
def swallow
  raise "zz"
rescue
end
class Noisy < StandardError
  def set_backtrace(bt)
    swallow
    super
  end
end
class Copied < StandardError
  def exception(*args)
    swallow
    super
  end
end
given = KeyError.new("k")
p caught { raise Noisy, "a", cause: given }.cause
p caught { raise Noisy, "a", ["x"], cause: given }.cause
p caught { raise Noisy.new("o"), "a", ["x"], cause: given }.cause
p caught { raise Copied.new("a"), "m", cause: given }.cause
p caught { begin; raise "in"; rescue; raise Noisy, "a", ["x"], cause: nil; end }.cause
p caught { begin; raise "in"; rescue; raise Copied.new("a"), "m", cause: nil; end }.cause

# an undefined set_backtrace or backtrace
class NoSetter < StandardError
  undef_method :set_backtrace
end
e = caught { raise NoSetter, "a", ["x"] }
p e.class, e.message
p caught { raise NoSetter }.class
class NoReader < StandardError
  undef_method :backtrace
  def set_backtrace(bt) = puts("not called")
end
p caught { raise NoReader }.class

# a kill inside the method stops the fiber or the thread ahead of its rescue
class Killer < StandardError
  def set_backtrace(bt) = Fiber.current.kill
end
class ReadKiller < StandardError
  def backtrace = Thread.current.kill
  def set_backtrace(bt) = nil
end
[Killer, ReadKiller].each do |c|
  went_on = false
  f = Fiber.new { begin; raise c; rescue StandardError; end; went_on = true }
  begin; f.resume; rescue Exception; end
  p went_on, f.alive?
  t = Thread.new do
    Thread.current.report_on_exception = false
    begin; raise c; rescue StandardError; end
    went_on = true
  end
  begin; t.join; rescue Exception; end
  p went_on
end

# a raise inside the method calls no method of a raise again
class Again < StandardError
  def calls = @calls
  def set_backtrace(bt)
    @calls = (@calls || 0) + 1
    raise self if @calls < 3
    super
  end
end
e = caught { raise Again }
p e.class, e.calls
class Nested < StandardError
  def set_backtrace(bt)
    @calls = (@calls || 0) + 1
    begin; raise self if @calls < 3; rescue Nested; end
    super
  end
  attr_reader :calls
end
p caught { raise Nested }.calls
p caught { raise Again }.calls

# a Thread#raise, a kill, a signal or a Timeout from outside waits for the
# end of the method, and is not dropped
require "timeout"
class Waits < StandardError
  class << self; attr_accessor :act; end
  def set_backtrace(bt)
    Waits.act.call
    puts "method ends"
    super
  end
end
def waiting
  q = Queue.new
  Waits.act = -> { q << 1; sleep 0.2 }
  t = Thread.new do
    Thread.current.report_on_exception = false
    begin
      begin
        raise Waits
      rescue Waits
        puts "rescued"
      end
    rescue KeyError => e
      puts "KeyError #{e.message}"
    ensure
      puts "ensure"
    end
  end
  q.pop
  yield t
  t.join
end
waiting { |t| t.raise(KeyError, "outside") }
waiting { |t| t.kill }
Waits.act = -> { sleep 0.2 }
begin
  Timeout.timeout(0.05) { raise Waits }
rescue Timeout::Error => e
  puts e.class
end
Waits.act = -> { Process.kill(:INT, Process.pid); sleep 0.1 }
begin
  begin
    raise Waits
  rescue Waits
    puts "rescued"
  end
rescue Interrupt
  puts "Interrupt"
end
trap(:USR1) { puts "trapped" }
Waits.act = -> { Process.kill(:USR1, Process.pid); sleep 0.1 }
p caught { raise Waits }.class
trap(:USR1, "DEFAULT")

# a return out of new or exception goes on, with no raise
class Leaves < StandardError
  class << self; attr_accessor :out; end
  def initialize(*args)
    Leaves.out&.call
    super
  end
  def exception(*args)
    Leaves.out&.call
    super
  end
end
def left_new
  Leaves.out = proc { return "left new" }
  raise Leaves
end
def left_exception(by)
  Leaves.out = nil
  o = Leaves.new("o")
  Leaves.out = proc { return "left exception, #{by}" }
  case by
  when :raise then raise o, "m"
  when :fiber
    f = Fiber.new { Fiber.yield }
    f.resume
    f.raise(o, "m")
  when :thread
    t = Thread.new { sleep }
    begin
      t.raise(o, "m")
    ensure
      t.kill
    end
  end
  "not left"
end
p left_new, left_exception(:raise), left_exception(:fiber), left_exception(:thread)
Leaves.out = nil

# raise of a class calls its own exception, as CRuby does
class Made < StandardError
  def self.exception(*args)
    puts "Made.exception #{args.inspect}"
    super
  end
end
p caught { raise Made }.message, caught { raise Made, "m" }.message
class Other < StandardError
  def self.exception(*) = KeyError.new("other")
end
p caught { raise Other }.class
f = Fiber.new { begin; Fiber.yield; rescue Exception => e; p e.class; end }
f.resume
f.raise(Other)

# a signal is held only while the main thread runs the method: not for a
# fiber that yields out of it, nor for the method of another thread
def interrupted
  Process.kill(:INT, Process.pid)
  sleep 0.1
  puts "no Interrupt"
rescue Interrupt
  puts "Interrupt"
end
class Yields < StandardError
  def set_backtrace(bt)
    super
    Fiber.yield(:in)
    puts "method ends"
  end
end
f = Fiber.new { begin; raise Yields; rescue Yields; :done; end }
p f.resume
interrupted
p f.resume
class Slow < StandardError
  class << self; attr_accessor :q; end
  def set_backtrace(bt)
    super
    Slow.q << 1
    sleep 0.3
    puts "method ends"
  end
end
Slow.q = Queue.new
t = Thread.new { begin; raise Slow; rescue Slow; :f; end }
Slow.q.pop
interrupted
p t.value

# a Fiber#raise into a method that has yielded is raised there, and dropped
class Dropped < StandardError
  def set_backtrace(bt)
    super
    Fiber.yield(:in)
    puts "not reached"
  end
end
f = Fiber.new { begin; raise Dropped, "first"; rescue => e; [e.class, e.message]; end }
p f.resume
p f.raise(ArgumentError, "into the method")
