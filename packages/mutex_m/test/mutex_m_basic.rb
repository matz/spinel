# An object that includes Mutex_m locks like a Thread::Mutex, and
# synchronize serialises threads on it.
require "mutex_m"

class Counter
  include Mutex_m
  attr_reader :n
  def initialize
    super
    @n = 0
  end
  def bump
    synchronize { @n += 1 }
  end
end

c = Counter.new
p c.locked?
c.lock
p c.locked?, c.try_lock
c.unlock
p c.locked?, c.try_lock
c.mu_unlock
p c.synchronize { :inside }, c.mu_locked?
threads = Array.new(4) { Thread.new { 250.times { c.bump } } }
threads.each(&:join)
p c.n
p Mutex_m::VERSION
