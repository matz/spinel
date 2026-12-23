# Exception#backtrace_locations and Exception#set_backtrace with Location arrays.
def raise_here
  raise RuntimeError, "boom"
end

e0 = RuntimeError.new("unraised")
p [e0.backtrace, e0.backtrace_locations]

begin
  raise_here
rescue => e1
  locs = e1.backtrace_locations
  p [:e1_locs, locs.class, locs.first.class, locs.first.lineno]
  p [:e1_same, e1.backtrace_locations.equal?(locs)]
  p [:e1_match, e1.backtrace.first == locs.first.to_s]

  # set_backtrace with Location array (without calling Location#to_s first)
  e2 = ArgumentError.new("copied")
  r = e2.set_backtrace(locs)
  p [:e2_ret, r.class, r.first.class, r.first.lineno]
  p [:e2_bt, e2.backtrace.first == locs.first.to_s]
  p [:e2_locs, e2.backtrace_locations.class, e2.backtrace_locations.first.class, e2.backtrace_locations.first.lineno]
  p [:e2_new_arr, e2.backtrace_locations.equal?(locs)]

  # set_backtrace(nil) clears #backtrace while keeping #backtrace_locations
  rnil = e2.set_backtrace(nil)
  p [:e2_nil, rnil, e2.backtrace, e2.backtrace_locations.first.lineno]

  # set_backtrace with String array clears #backtrace_locations and returns the array
  e3 = RuntimeError.new("strs")
  r3 = e3.set_backtrace(["a.rb:1:in 'foo'"])
  p [:e3_strs, r3, e3.backtrace, e3.backtrace_locations]

  # set_backtrace with single String returns 1-element Array
  e4 = RuntimeError.new("str")
  r4 = e4.set_backtrace("b.rb:2")
  p [:e4_str, r4, e4.backtrace, e4.backtrace_locations]

  # set_backtrace with empty Array clears #backtrace_locations
  e5 = RuntimeError.new("empty")
  r5 = e5.set_backtrace([])
  p [:e5_empty, r5, e5.backtrace, e5.backtrace_locations]

  # mixed Location and String raises TypeError
  begin
    RuntimeError.new("bad").set_backtrace([locs.first, "a.rb:1"])
  rescue TypeError => te
    p [:mixed, te.message]
  end
end

# a raise after set_backtrace(nil) takes new Locations
begin
  raise_here
rescue => e6
  e6.backtrace_locations
  e6.set_backtrace(nil)
  begin
    raise e6
  rescue => e7
    p [:again, e7.backtrace_locations.map(&:lineno)]
  end
end

# the given String Array is the one kept
begin
  raise_here
rescue => e8
  a = e8.backtrace
  x = RuntimeError.new("same")
  p [:same, x.set_backtrace(a).equal?(a), x.backtrace.equal?(a)]
end
