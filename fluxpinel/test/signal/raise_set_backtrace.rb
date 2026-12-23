# The signals of a raise that runs a set_backtrace of the program. These
# are not in test/m3: a host build keeps the default of the system for
# SIGINT and SIGTERM, and can run a trap block later than CRuby does, so
# make test-host does not run them.

def caught; yield; rescue Exception => e; e; end

# a signal of the main thread waits for the end of the method
class Waits < StandardError
  class << self; attr_accessor :act; end
  def set_backtrace(bt)
    Waits.act.call
    puts "method ends"
    super
  end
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
