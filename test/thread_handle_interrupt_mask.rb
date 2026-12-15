# Thread.handle_interrupt(mask) { } runs its block and answers its value,
# holding the #raise and #kill of the running thread that the mask names
# (:never, and :on_blocking outside a blocking wait) until the block ends,
# where a held one is raised. Thread.pending_interrupt? tells whether one
# waits, of a class when given one. Both raised NoMethodError, so
# ActiveSupport's ThreadMonitor#synchronize did.

p Thread.handle_interrupt(Exception => :never) { 1 + 1 }
p Thread.handle_interrupt(Object => :immediate) { |x| x }
p Thread.pending_interrupt?
p Thread.pending_interrupt?(RuntimeError)

class Stop < StandardError; end

begin
  Thread.handle_interrupt(Stop => :never) do
    Thread.current.raise Stop, "held on main"
    p Thread.pending_interrupt?(Stop)
  end
rescue Stop => e
  puts e.message
end

past_raise = false
begin
  Thread.handle_interrupt(Stop => :on_blocking) do
    Thread.current.raise Stop, "held until a wait on main"
    past_raise = true
    Queue.new.pop(timeout: 1)
    puts "not reached"
  end
rescue Stop => e
  puts e.message
  p past_raise
end

log = []
t = Thread.new do
  begin
    Thread.handle_interrupt(StandardError => :never) do
      Thread.current.raise Stop, "held"
      log << "after the raise"
      log << Thread.pending_interrupt?
      log << Thread.pending_interrupt?(Stop)
      log << Thread.pending_interrupt?(IOError)
      log << Thread.pending_interrupt?(Exception)
      :block_value
    end
    log << "not reached"
  rescue Stop => e
    log << "rescued #{e.message}"
  end
  log << Thread.pending_interrupt?

  # the innermost mask decides: :immediate inside :never raises at once
  begin
    Thread.handle_interrupt(Exception => :never) do
      Thread.handle_interrupt(Stop => :immediate) do
        Thread.current.raise Stop, "inner"
        log << "not reached"
      end
    end
  rescue Stop => e
    log << "rescued #{e.message}"
  end

  # a mask of another class lets it through
  begin
    Thread.handle_interrupt(IOError => :never) do
      Thread.current.raise Stop, "unmasked"
      log << "not reached"
    end
  rescue Stop => e
    log << "rescued #{e.message}"
  end

  # a held interrupt goes ahead of the block's own exception
  begin
    Thread.handle_interrupt(Stop => :on_blocking) do
      Thread.current.raise Stop, "pending"
      raise ArgumentError, "own"
    end
  rescue => e
    log << "#{e.class}: #{e.message}"
  end

  # a thread's kill of itself is at once, mask or not
  Thread.handle_interrupt(Object => :never) do
    Thread.current.kill
    log << "not reached"
  end
end
t.join
puts log
p t.alive?

# another thread's kill is held by Object (an ancestor of Integer, as CRuby
# takes a kill for), through a blocking wait, and done as the block ends
ready = Queue.new
go = Queue.new
out = []
k = Thread.new do
  Thread.handle_interrupt(Object => :never) do
    ready << 1
    out << go.pop
    out << Thread.pending_interrupt?(Exception)
    out << Thread.pending_interrupt?(Integer)
  end
  out << "not reached"
end
ready.pop
k.kill
go << "popped"
k.join
p out, k.alive?

begin
  Thread.handle_interrupt(Exception => :sometimes) { 1 }
rescue ArgumentError => e
  p e.message
end
begin
  Thread.handle_interrupt(1) { 1 }
rescue TypeError => e
  p e.message
end

# ActiveSupport's ThreadMonitor#synchronize: the block handed on with &block
class TM
  EXCEPTION_NEVER = { Exception => :never }.freeze
  EXCEPTION_IMMEDIATE = { Exception => :immediate }.freeze

  def initialize
    @owner = nil
    @count = 0
    @mutex = Mutex.new
  end

  def synchronize(&block)
    Thread.handle_interrupt(EXCEPTION_NEVER) do
      mon_enter
      begin
        Thread.handle_interrupt(EXCEPTION_IMMEDIATE, &block)
      ensure
        mon_exit
      end
    end
  end

  private

  def mon_enter
    @mutex.lock if @owner != Thread.current
    @owner = Thread.current
    @count += 1
  end

  def mon_exit
    @count -= 1
    return unless @count == 0
    @owner = nil
    @mutex.unlock
  end
end

m = TM.new
r = m.synchronize { m.synchronize { 42 } }
p r
p(m.synchronize { :x })
begin
  m.synchronize { raise "boom" }
rescue => e
  p e.message
end
