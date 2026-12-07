# Regression cases for explicit String representation conversions.

# 1. Range-or-Integer index assignment on a String Array consumed as a handle.
def assign_str_elem(a, idx)
  r = (a[idx] = +"z")
  r << "!"
  r
end

a1 = [+"a", +"b"]
p assign_str_elem(a1, 0)
p a1
a2 = [+"a", +"b", +"c"]
p assign_str_elem(a2, 0..1)
p a2

# 2. Nullable String receiver include? with an effectful String argument.
def check_inc(s, log)
  s.include?(+"x".tap { |t| log << t })
rescue NoMethodError
  :no_method
end

log = []
p check_inc("axb", log)
p check_inc(nil, log)
p log

# 3. Deferred return of a String handle through ensure into a poly return.
def with_yield
  yield
ensure
  @cleaned = true
end

def poly_ensure_return(flag)
  return 42 unless flag
  s = +"hello"
  with_yield do
    return s
  end
end

r1 = poly_ensure_return(true)
p r1
p poly_ensure_return(false)

# 4. Class-variable and constant tuple stores of nil into String slots.
class StrTupleConfig
  @@s = +"init"
  def self.reset
    @@s, keep = nil, 0
    [@@s, keep]
  end
  def self.set_val(v)
    @@s, keep = v, 1
    [@@s, keep]
  end
end

p StrTupleConfig.reset
p StrTupleConfig.set_val(+"ok")

# 5. String call taking a literal nil argument retains its returned String.
require "stringio"
s_read = StringIO.new("abc").read(nil)
p s_read
