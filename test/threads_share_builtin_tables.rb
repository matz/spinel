# The tables behind ObjectSpace.define_finalizer, ThreadGroup and a
# MonitorMixin object's monitor are every thread's: threads that use them at
# once lose nothing and break nothing.
require "monitor"

def at_once(n)
  go = false
  ths = n.times.map { |t| Thread.new { nil until go; yield t } }
  go = true
  ths.map(&:value)
end

p at_once(8) { 300.times { ObjectSpace.define_finalizer(Object.new, proc { }) }; :ok }.tally

kept = Array.new(8) { Object.new }
p at_once(8) { |t|
  200.times { ObjectSpace.define_finalizer(kept[t], proc { }); ObjectSpace.undefine_finalizer(kept[t]) }
  :ok
}.tally

g = ThreadGroup.new
p at_once(8) { 30.times { t = Thread.new { 1 }; g.add(t); t.join }; :ok }.tally, g.list.size

# a new thread is in its maker's group
q = Queue.new
made = Thread.new { q.pop; Thread.new { q.pop } }
g.add(made)
q << 1
inner = made.value
p g.list == [inner], ThreadGroup::Default.list.include?(inner)
ThreadGroup::Default.add(inner)
p g.list.size, ThreadGroup::Default.list.include?(inner)
q << 2
inner.join
begin
  g.add(1)
rescue TypeError => e
  puts e.message
end
p ThreadGroup.constants, MonitorMixin.constants

class Account
  include MonitorMixin
  attr_reader :n
  def initialize
    super()
    @n = 0
  end
  def add = synchronize { v = @n; 200.times { v += 1 }; @n = v }
end
bad = 0
300.times do
  a = Account.new
  at_once(4) { a.add }
  bad += 1 if a.n != 800
end
p bad
