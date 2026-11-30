# A boxed Thread's name=, priority=, report_on_exception=, priority, stop?,
# wakeup and run beside a program class's attr_accessor and its own defs.

class Job
  attr_accessor :name, :priority
  def stop? = :jobstop
end

class Task
  def name=(v); @n = v; end
  def report_on_exception=(v); @r = v; end
  def run = :taskrun
  def wakeup = :taskwake
end

ready = Queue.new
t = Thread.new { ready << 1; sleep; 5 }
ready.pop
500.times { break if t.status == "sleep"; sleep 0.01 }
raise "the worker did not sleep" unless t.status == "sleep"

[t, Job.new].each do |x|
  p(x.name = "n")
  p x.name
  x.priority = 2
  p x.priority
  p x.stop?
end

[t, Job.new].each do |x|
  p x.public_send(:priority=, 1)
  p x.send(:name=, "s")
  p [x.priority, x.name]
end

[Task.new, t].each do |x|
  p(x.name = "m")
  p(x.report_on_exception = false)
end
p t.name
p t.report_on_exception
a = [Task.new, t]
p a[0].run, a[0].wakeup
p a[1].wakeup.equal?(t)
p t.join(5).value
