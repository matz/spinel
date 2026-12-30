# What a Proc called through its Method stores into its argument.
def t; yield; rescue NameError, ArgumentError, TypeError => e; puts "#{e.class}: #{e.message}"; end
pr = proc { |*r| r[0][0] = "s" }
f = [1]
t { pr.method(:call).call(f); p f }
f = [1]
t { pr.method(:call).unbind.bind(pr).call(f); p f }
f = [1]
t { pr.method(:yield).call(f); p f }
f = [1]
t { pr.method(:===).call(f); p f }
f = [1]
t { pr.method(:[]).call(f); p f }
f = [1]
t { pr.method(:call).to_proc.call(f); p f }
g = [1]
m = pr.method(:call)
t { m.call(g); p g }
h = [1]
t { m.(h); p h }
h = [1]
t { m[h]; p h }
l = lambda { |a| a << "x" }
k = [1]
t { l.method(:call).call(k); p k }
k = { a: 1 }
l2 = lambda { |a| a["x"] = :y }
t { l2.method(:call).call(k); p k }
def mm(a) = a << "z"
k = [1]
t { method(:mm).call(k); p k }
k = [1]
t { method(:mm).method(:call).call(k); p k }
k = [1]
t { pr.send(:call, k); p k }
k = [1]
t { pr.public_send(:call, k); p k }
k = [1]
t { [k].each(&pr.method(:call)); p k }
