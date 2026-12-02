# A Thread read back from an Array: its name=, report_on_exception=,
# priority, priority=, wakeup, run and stop?, and respond_to? for them.
# spinel: int64

ready = Queue.new
t = Thread.new { ready << 1; sleep; :woken }
x = [t, 1][0]
ready.pop
500.times { break if x.status == "sleep"; sleep 0.01 }
raise "the worker did not sleep" unless x.status == "sleep"

p(x.name = "worker")
p x.name
p(x.report_on_exception = false)
p x.report_on_exception
x.report_on_exception = nil
p x.report_on_exception
p x.priority
p(x.priority = 10)
p x.priority
x.priority = -2.7
p x.priority
[nil, :high, "3"].each do |v|
  begin
    x.priority = v
  rescue TypeError => e
    p e.message
  end
  begin
    t.priority = v
  rescue TypeError => e
    p e.message
  end
end
p x.priority
[[:boxed, x], [:typed, t]].each do |k, r|
  s = +"wk"
  r.name = s
  s << "X"
  p [k, r.name, r.name.frozen?]
  begin
    r.name = :sym
  rescue TypeError => e
    p [k, e.message, r.name]
  end
  begin
    r.name = "a\0b"
  rescue ArgumentError => e
    p [k, e.message, r.name]
  end
  begin
    r.priority = 2**31
  rescue RangeError => e
    p [k, e.message]
  end
  begin
    r.priority = -2**31 - 1
  rescue RangeError => e
    p [k, e.message]
  end
end
p x.stop?
p x.wakeup.equal?(t)
p x.join(5).equal?(t)
p x.value
p x.stop?

u = Thread.new { ready << 1; sleep; 2 }
y = [u, "s"][0]
ready.pop
500.times { break if y.status == "sleep"; sleep 0.01 }
raise "the worker did not sleep" unless y.status == "sleep"
p y.run.equal?(u)
p y.join(5).value

begin
  x.wakeup
rescue ThreadError => e
  p e.message
end

z = [1, t][0]
begin
  z.priority
rescue NoMethodError => e
  p e.message
end
begin
  z.wakeup
rescue NoMethodError => e
  p e.message
end
begin
  z.run
rescue NoMethodError => e
  p e.message
end
begin
  z.stop?
rescue NoMethodError => e
  p e.message
end
begin
  z.name = "a"
rescue NoMethodError => e
  p e.message
end
begin
  z.priority = 1
rescue NoMethodError => e
  p e.message
end

p %i[name= report_on_exception= priority priority= wakeup run stop?
     keys fetch thread_variable_get thread_variable_set thread_variable?].map { |m| x.respond_to?(m) }
