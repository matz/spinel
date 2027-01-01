require_relative 'cxl_sample'
$stdout.sync = true
def status(pid) = Process.wait2(pid)[1].then { |s| [s.exitstatus, s.termsig] }
def used = [CxlSample.serialized, CxlSample.unlocked, CxlSample.callback { |n| CxlSample.serialized + n }]
# before a thread: the lock is held where a callback forks
p status(fork { exit!(used == [1, 2, 4] ? 3 : 4) })
p CxlSample.callback { |n| status(fork { exit!(used == [1, 2, 4] ? 3 : 4) }) == [3, nil] ? n : 0 }
# NUM2LONG calls to_int with the lock held, and the child returns through it
class Forker
  attr_reader :pid
  def to_int
    @pid = fork
    3
  end
end
def converted
  object = Forker.new
  n = CxlSample.convert(object)
  exit!(n + CxlSample.serialized) unless object.pid
  p status(object.pid)
end
converted
sleeper = Thread.new { sleep }
sleep 0.02
# with a block, from the main thread, a callback, another thread and a callback there
forks = { main: -> { fork { p used; Thread.new { p used }.join; GC.start; exit!(3) } },
          callback: -> { pid = nil; CxlSample.callback { |n| pid = fork { p used; GC.start; exit!(5) }; n }; pid } }
forks.each { |name, body| p [name, status(body.call)] }
forks.each { |name, body| p [name, Thread.new { status(body.call) }.value] }
# without a block
[-> { fork }, -> { Thread.new { fork.tap { |pid| (p used; exit!(6)) unless pid } }.value }].each do |body|
  pid = body.call
  unless pid
    p used
    exit!(6)
  end
  p status(pid)
end
# the child returns through the C function that called the block
def through
  pid = nil
  n = CxlSample.callback { |k| pid = fork; k }
  exit!(n + CxlSample.serialized) unless pid
  p status(pid)
end
through
converted
Thread.new { through; converted }.join
# the body returns, raises, and forks again
p status(fork { p used })
p status(fork { $stderr = File.open(File::NULL, 'w'); raise 'child' })
p status(fork { exit!(status(fork { exit!(used == [1, 2, 4] ? 7 : 8) })[0]) })
# other threads inside the extension at the fork
busy = Array.new(3) { Thread.new { 200.times { used } } }
p Array.new(5) { status(fork { exit!(used == [1, 2, 4] ? 3 : 4) }) }.uniq
busy.each(&:join)
p used, sleeper.alive?
exit!(0)
