# Kernel#format, Integer and sleep given a nil that reaches the call at run time.
def attempt
  yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

fmt = ARGV.size > 100 ? "1" : nil
attempt { p format(fmt) }
attempt { p sprintf(fmt) }
attempt { p Kernel.format(fmt) }
attempt { p format(fmt, 1) }
attempt { p format("%s|%d", fmt, 3) }
attempt { p format("ok %d", 1) }
spec = "%d!"
attempt { p format(spec, 3) }
attempt { p format(spec.dup, 4) }
attempt { p format(ARGV.first, 4) }

def f(x) = format(x)
def i(x) = Integer(x)
def ib(x) = Integer(x, 8)
attempt { p f(nil) }
attempt { p f("a") }
attempt { p i(nil) }
attempt { p i("7") }
attempt { p ib(nil) }
attempt { p ib("17") }

attempt { p Integer(fmt) }
attempt { p Integer(fmt, 16) }
attempt { p Integer(nil) }
attempt { p Integer(nil, 16) }
attempt { p Integer(fmt, 0) }
attempt { p Integer(nil, 0) }
attempt { p Integer(fmt, -8) }
attempt { p Integer("10", nil) }
attempt { p Integer(fmt, 0, exception: false) }
attempt { p Integer(fmt, exception: false) }
attempt { p Integer(fmt, 16, exception: false) }
attempt { p Integer(nil, exception: false) }
attempt { p Integer("zz", exception: false) }
attempt { p Integer(5, 16) }
attempt { p Integer(ARGV.first) }
attempt { p Integer(ARGV.first, 2) }

class Holder
  def initialize(v) = @v = v
  def fmt = format(@v)
  def int = Integer(@v)
  def nap = sleep(@v)
end
attempt { p Holder.new(nil).fmt }
attempt { p Holder.new(nil).int }
attempt { p Holder.new("7").int }

# sleep(nil) sleeps until woken, here by Thread#run
n = ARGV.size > 100 ? 5 : nil
fl = ARGV.size > 100 ? 0.5 : nil
[-> { sleep(n) }, -> { sleep(fl) }, -> { sleep(nil) }, -> { Holder.new(nil).nap }].each do |nap|
  t = Thread.new { begin; nap.call; puts "woke"; rescue Exception => e; puts e.class; end }
  i = 0
  while t.status == "run" && i < 500   # until the worker sleeps (or ends), at most 5 s
    sleep 0.01
    i += 1
  end
  puts t.status
  t.run
  t.join
end
n = 0.01 if ARGV.size < 100
p sleep(n)
