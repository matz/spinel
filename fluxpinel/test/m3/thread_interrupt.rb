module DeferredInterrupt
end

class DeferredError < StandardError
  include DeferredInterrupt
end

p Thread.handle_interrupt(Exception => :never) { |value| [value, :result] }
p Thread.pending_interrupt?

class InterruptMask
  private

  def to_hash
    { DeferredError => :never }
  end
end
p Thread.handle_interrupt(InterruptMask.new) { :coerced_mask }

begin
  Thread.handle_interrupt(StandardError => :never) do
    Thread.current.raise DeferredError, "held"
    p [Thread.pending_interrupt?, Thread.pending_interrupt?(DeferredError), Thread.pending_interrupt?(IOError)]
    Thread.handle_interrupt(DeferredError => :immediate) { puts "unexpected block" }
  end
rescue DeferredError => error
  puts error.message
end
p Thread.pending_interrupt?

begin
  Thread.handle_interrupt(DeferredError => :on_blocking) do
    Thread.current.raise DeferredError, "blocking"
    p Thread.pending_interrupt?
    Queue.new.pop(timeout: 1)
    puts "unexpected timeout"
  end
rescue DeferredError => error
  puts error.message
end

begin
  Thread.handle_interrupt(DeferredError => :on_blocking) do
    Thread.current.raise DeferredError, "sleep"
    sleep(0)
    puts "unexpected return from sleep"
  end
rescue DeferredError => error
  puts error.message
end

reader, writer = IO.pipe
begin
  Thread.handle_interrupt(DeferredError => :on_blocking) do
    Thread.current.raise DeferredError, "select"
    IO.select([reader], nil, nil, 0.01)
    puts "unexpected timeout from select"
  end
rescue DeferredError => error
  puts error.message
ensure
  reader.close
  writer.close
end

begin
  Thread.handle_interrupt(DeferredInterrupt => :never, DeferredError => :immediate) do
    Thread.current.raise DeferredError, "class before included module"
    puts "unexpected deferral"
  end
rescue DeferredError => error
  puts error.message
end

p(Thread.handle_interrupt(Exception => :never) { break :break_value })
p catch(:done) {
  Thread.handle_interrupt(Exception => :never) { throw :done, :throw_value }
}

def leave_mask
  Thread.handle_interrupt(Exception => :never) { return :return_value }
end
p leave_mask

begin
  Thread.handle_interrupt(Exception => :never) { raise ArgumentError, "block exception" }
rescue ArgumentError => error
  puts error.message
end

begin
  Thread.handle_interrupt(Exception => :never) do
    Thread.current.raise DeferredError, "interrupt before break"
    break :unexpected
  end
rescue DeferredError => error
  puts error.message
end

begin
  Thread.current.raise DeferredError, "unmasked"
rescue DeferredError => error
  puts error.message
end

ready = Queue.new
resume = Queue.new
target = Thread.new do
  begin
    Thread.handle_interrupt(DeferredInterrupt => :never) do
      ready << true
      raise "resume timed out" unless resume.pop(timeout: 5)
      p Thread.pending_interrupt?(DeferredInterrupt)
    end
  rescue DeferredError => error
    puts error.message
  end
end
raise "ready timed out" unless ready.pop(timeout: 5)
target.raise DeferredError, "sent by another thread"
resume << true
raise "join timed out" unless target.join(5)

begin
  Thread.handle_interrupt({})
rescue ArgumentError => error
  puts error.message
end

begin
  Thread.handle_interrupt(Exception => :later) {}
rescue ArgumentError => error
  puts error.message
end

# two raises of the running thread that the mask holds arrive in order: the
# first as the block ends, the second at the next blocking call
class FirstHeld < StandardError; end
class SecondHeld < StandardError; end
held = []
begin
  Thread.handle_interrupt(Exception => :never) do
    Thread.current.raise(FirstHeld, "one")
    Thread.current.raise(SecondHeld, "two")
    held << :in_block
  end
rescue => error
  held << error.message
end
begin
  sleep 0.01
  held << :after_sleep
rescue => error
  held << error.message
end
p held

# a mask entered before a constant names the class holds its raise
unnamed = Class.new(StandardError)
named_late = []
begin
  Thread.handle_interrupt(unnamed => :never) do
    Object.const_set(:NamedLate, unnamed)
    Thread.current.raise(unnamed, "held after naming")
    named_late << :in_block
  end
rescue => error
  named_late << error.message
end
p named_late

# an exception built before a constant names its class, and a mask entered
# under a temporary name, match the class whatever it is called now
# 1: an exception built before its class is named
k1 = Class.new(StandardError)
err1 = k1.new("built early")
Object.const_set(:EarlyNamed, k1)
r = []
begin
  Thread.handle_interrupt(EarlyNamed => :never) do
    Thread.current.raise(err1)
    r << :held
  end
rescue => e
  r << e.message
end
begin
  Thread.handle_interrupt(StandardError => :never) do
    Thread.current.raise(err1)
    r << :held_by_parent
  end
rescue => e
  r << e.message
end
p r
p err1.class.superclass

# 3: a mask entered under a temporary name, then a constant names the class
k3 = Class.new(StandardError)
k3.set_temporary_name("tmp_error")
r = []
begin
  Thread.handle_interrupt(k3 => :never) do
    Object.const_set(:TmpNamed, k3)
    Thread.current.raise(k3, "temp")
    r << :held
  end
rescue => e
  r << e.message
end
p r

# IO::EAGAINWaitReadable is published with its wait module
p IO::EAGAINWaitReadable.ancestors.take(4)

# a Fiber the thread resumes inside a mask runs under it
begin
  Thread.handle_interrupt(Exception => :never) do
    Fiber.new do
      Thread.current.raise(RuntimeError, "held")
      puts "inside"
    end.resume
    puts "resumed"
  end
rescue => e
  puts "rescued #{e.message}"
end
# a Fiber made before the mask
f = Fiber.new do
  Thread.current.raise(RuntimeError, "held2")
  puts "inside2"
end
begin
  Thread.handle_interrupt(Exception => :never) do
    f.resume
    puts "resumed2"
  end
rescue => e
  puts "rescued #{e.message}"
end
# an inner mask in the Fiber overrides
begin
  Thread.handle_interrupt(Exception => :never) do
    Fiber.new do
      Thread.handle_interrupt(Exception => :immediate) do
        Thread.current.raise(RuntimeError, "now")
        puts "not here"
      end
    rescue => e
      puts "fiber rescued #{e.message}"
    end.resume
    puts "resumed3"
  end
rescue => e
  puts "rescued #{e.message}"
end
# A mask a Fiber enters stays in force on the thread after the Fiber
# yields, until its block ends
f = Fiber.new do
  Thread.handle_interrupt(RuntimeError => :never) do
    Fiber.yield
    puts "fiber resumed under its mask"
  end
rescue => e
  puts "fiber: #{e.message}"
end
f.resume
begin
  Thread.current.raise(RuntimeError, "held past the yield")
  sleep 0.01
  puts "main waited with the raise held"
  f.resume
rescue => e
  puts "main: #{e.message}"
end
# two classes of the same temporary name: the mask holds its own class only
k1 = Class.new(StandardError) { set_temporary_name("same") }
k2 = Class.new(StandardError) { set_temporary_name("same") }
p k2.new.class == k2
begin
  Thread.handle_interrupt(k2 => :never) do
    Thread.current.raise(k2, "k2")
    puts "k2 held"
  end
rescue => e
  p [e.message, e.class == k2]
end
begin
  Thread.handle_interrupt(k2 => :never) do
    Thread.current.raise(k1, "k1")
    puts "not here"
  end
rescue => e
  p [e.message, e.class == k1]
end
