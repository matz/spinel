# Regression test for root_kinds_at cache key in codegen_call_poly.c:
# Must not contain any `< BasicObject` blank-slate class (otherwise e->blank
# adds the blank slate to ahead[] and masks the nahead==1 collision).
# 1. Ordinary boxed call (ahead=["IO"]) then rebound vcall (ahead=["BasicObject"]):
#    non-guard value (Integer) in instance_eval must still raise NameError, not
#    enter the guarded Object#lineno dispatcher (which raises NoMethodError).
# 2. Rebound vcall (ahead=["BasicObject"]) then ordinary boxed call (ahead=["IO"]):
#    both IO and Regexp must still dispatch properly and Integer raise NoMethodError.
class Regexp
  def lineno
    :re_lineno
  end
  def sync
    :re_sync
  end
end

File.open("/dev/null") do |io|
  [io, /a/, 1].each do |v|
    begin
      p [:lineno_call, v.lineno]
    rescue NoMethodError => e
      p [:lineno_call, e.class, e.name]
    end
  end
  [/a/, io, 1].each do |v|
    begin
      p [:lineno_ie, v.instance_eval { lineno }]
    rescue NameError => e
      p [:lineno_ie, e.class, e.name]
    end
  end

  [/a/, io, 1].each do |v|
    begin
      p [:sync_ie, v.instance_eval { sync }]
    rescue NameError => e
      p [:sync_ie, e.class, e.name]
    end
  end
  [io, /a/, 1].each do |v|
    begin
      p [:sync_call, v.sync]
    rescue NoMethodError => e
      p [:sync_call, e.class, e.name]
    end
  end
end
