# Internal-goto expansions (rescue/retry, loop break, pattern match) before
# a diverging unresolved call still count as diverging in typed slots/ternaries.
def diverge_after_retry_ter(ok, u)
  n = 0
  ok ? 42 : (begin; n += 1; raise "e" if n == 1; rescue; retry; end; u.no_such_xyz)
end

def diverge_after_break_ter(ok, u)
  ok ? 42 : ([1, 2, 3].each { |x| break x if x == 2 }; u.no_such_xyz)
end

def diverge_after_pm_ter(v, ok, u)
  ok ? 42 : (case v; in [a, b]; a; else; 0; end; u.no_such_xyz)
end

def diverge_after_retry_str(ok, u)
  n = 0
  s = +"a"
  if !ok
    s = (begin; n += 1; raise "e" if n == 1; rescue; retry; end; u.no_such_xyz)
  end
  s << "!"
end

p [diverge_after_retry_ter(true, Object.new),
   diverge_after_break_ter(true, Object.new),
   diverge_after_pm_ter([1, 2], true, Object.new),
   diverge_after_retry_str(true, Object.new)]

begin
  diverge_after_retry_str(false, Object.new)
rescue NoMethodError
  p :retry_diverge_nomethod
end
