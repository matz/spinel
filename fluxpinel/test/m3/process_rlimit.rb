# Process.getrlimit and Process.setrlimit, with the RLIMIT constants: the
# soft and the hard limit of a resource, named by a constant, a Symbol or
# a String.
p Process::RLIMIT_NOFILE.class, Process::RLIMIT_CORE.class, Process::RLIMIT_CPU.class, Process::RLIM_INFINITY.class
p %w[AS CORE CPU DATA FSIZE NOFILE NPROC STACK].all? { |r| Process.const_defined?("RLIMIT_#{r}") }
soft, hard = Process.getrlimit(:NOFILE)
p soft.class, hard.class, soft <= hard
p Process.getrlimit("NOFILE") == [soft, hard], Process.getrlimit(Process::RLIMIT_NOFILE) == [soft, hard]
p Process.getrlimit(:CORE).size, Process.getrlimit(:STACK).size, Process.getrlimit(:CPU).size
p Process.setrlimit(:NOFILE, soft, hard), Process.getrlimit(:NOFILE) == [soft, hard]
# the soft limit may always come down, and go back up to the hard limit
lower = soft > 16 ? soft - 1 : soft
p Process.setrlimit(:NOFILE, lower), Process.getrlimit(:NOFILE) == [lower, lower]
Process.setrlimit(:NOFILE, soft, lower) rescue p $!.class
p Process.getrlimit(:NOFILE).first <= lower
begin
  Process.getrlimit(:NOPE)
rescue ArgumentError => e
  p e.message
end
begin
  Process.setrlimit(:NOPE, 1)
rescue ArgumentError => e
  p e.message
end
begin
  Process.getrlimit(nil)
rescue TypeError => e
  p e.class
end

# the limit values: an Integer of the width of the type (a Bignum on
# Linux), the names INFINITY, SAVED_MAX and SAVED_CUR, a Float, and nil
# for the hard limit, which takes the soft one; the forms CRuby refuses
p Process::RLIM_SAVED_MAX == Process::RLIM_INFINITY, Process::RLIM_SAVED_CUR == Process::RLIM_INFINITY
fs_soft, fs_hard = Process.getrlimit(:FSIZE)
# where the infinity is a Bignum (Linux), so is the limit one below it; the
# hard limit stays, since only root can raise it back
if Process::RLIM_INFINITY.bit_length > 63 && fs_hard == Process::RLIM_INFINITY
  Process.setrlimit(:FSIZE, Process::RLIM_INFINITY - 1, Process::RLIM_INFINITY)
  p Process.getrlimit(:FSIZE)[0] == Process::RLIM_INFINITY - 1
else
  p true
end
if fs_hard == Process::RLIM_INFINITY
  Process.setrlimit(:FSIZE, :INFINITY, "SAVED_MAX")
  p Process.getrlimit(:FSIZE) == [Process::RLIM_INFINITY, Process::RLIM_INFINITY]
  Process.setrlimit(:FSIZE, 2.0**20, :SAVED_CUR)
  p Process.getrlimit(:FSIZE) == [2**20, Process::RLIM_INFINITY]
  Process.setrlimit(:FSIZE, fs_soft, fs_hard)
else
  p true, true
end
c_soft, c_hard = Process.getrlimit(:CORE)
Process.setrlimit(:CORE, c_soft, nil)
p Process.getrlimit(:CORE) == [c_soft, c_soft]
# an Integer past the type is a RangeError; a build whose Integer cannot
# overflow (the host, in raise mode) has no such value, and says the same
big = (2**70 rescue nil)
[big, big && -big, big && -1 - big].each do |v|
  if v
    begin
      Process.setrlimit(:CORE, v)
    rescue RangeError => e
      p e.class
    end
  else
    p RangeError
  end
end
["RLIMIT_NOFILE", "nofile", "NO\0FILE", :RLIMIT_CORE].each do |n|
  Process.getrlimit(n)
rescue ArgumentError => e
  p e.message
end
["RLIM_INFINITY", "1", :infinity].each do |v|
  Process.setrlimit(:CORE, v)
rescue ArgumentError => e
  p e.message
end
# an Errno names the call
begin
  Process.getrlimit(99999)
rescue SystemCallError => e
  p e.class, e.message
end
# CRuby converts soft, then hard (defaulting nil/omitted hard to soft), then resource
begin
  Process.setrlimit(:NOPE, :BAD_CUR, :BAD_MAX)
rescue ArgumentError => e
  p e.message
end
calls = 0
cur_obj = Object.new
cur_obj.define_singleton_method(:to_int) { calls += 1; c_soft }
Process.setrlimit(:CORE, cur_obj)
p [:setrlimit_to_int_calls, calls]
# Exercise the unsigned half even when the host's core limit is small.
# An invalid resource lets both conversions run without changing a limit.
wide = (2**63 rescue nil)
if wide
  wrapped = Object.new
  wrapped.define_singleton_method(:to_int) { wide }
  errors = [wide, wrapped].map do |limit|
    Process.setrlimit(:NOPE, limit, :INFINITY)
  rescue ArgumentError, RangeError => e
    e.class
  end
  p errors.first == errors.last
else
  p true
end
class MissingLimit
  def respond_to_missing?(name, priv)
    p name if name == :to_int
    false
  end
  def method_missing(name, *args) = super
end
begin
  Process.setrlimit(:NOPE, MissingLimit.new)
rescue TypeError => e
  p e.class
end
res_obj = Object.new
res_obj.define_singleton_method(:to_str) { "CORE" }
p [:getrlimit_to_str, Process.getrlimit(res_obj) == Process.getrlimit(:CORE)]
# non-finite floats raise RangeError instead of UB
[Float::NAN, Float::INFINITY, -Float::INFINITY].each do |f|
  begin
    Process.setrlimit(:CORE, f)
  rescue RangeError => e
    p e.class
  end
end
