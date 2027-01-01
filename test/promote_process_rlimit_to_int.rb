# spinel: int64
# spinel: gc-stress
# A wrapped limit gets the same platform range check as a direct Integer.
# Use a bad resource so that no limit is actually set.
class WideLimit
  def to_int = 2**63
end

def limit_error(limit)
  Process.setrlimit(:NOPE, limit, :INFINITY)
rescue ArgumentError, RangeError => e
  e.class
end

p limit_error(WideLimit.new) == limit_error(2**63)
