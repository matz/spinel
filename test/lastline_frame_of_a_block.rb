# $_ belongs to the frame: a thread's or fiber's block has its own, which a
# proc in it reads, and a block given to the program's own Thread.start or
# Fiber.new shares its method's.
def proc_in_thread
  $_ = "outer"
  seen = Thread.new { pr = proc { |i| [i, $_] }; pr.call(1) }.value
  [seen, $_]
end
p proc_in_thread

def proc_in_fiber = Fiber.new { -> { proc { $_ }.call }.call }.resume
p proc_in_fiber

$_ = "top"
Thread.new { pr = proc { p $_ }; pr.call }.value
p $_

def proc_in_inner_thread
  Thread.new { [Thread.new { proc { $_ }.call }.value, proc { $_ }.call] }.value
end
p proc_in_inner_thread

def procs_in_threads(xs)
  ts = xs.map { |x| Thread.new { $_ = x; pr = proc { $_ }; sleep 0.02; pr.call } }
  ts.map(&:value)
end
p procs_in_threads(["a", "b", "c"])

# (a method with a version for each class of its argument)
def by_class(v)
  pr = proc { $_ }
  if v.is_a?(Integer)
    ["int", pr.call]
  else
    ["other", pr.call]
  end
end
p by_class(1)
p by_class(1.0)

def thread_by_class(v)
  kind = v.is_a?(Integer) ? "int" : "other"
  Thread.new { pr = proc { [kind, $_] }; pr.call }.value
end
p thread_by_class(1)
p thread_by_class(1.0)
