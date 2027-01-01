# Kernel#Integer and Kernel#Float must evaluate an unconvertible argument once
# before raising TypeError.
$n = 0
def make_sym
  $n += 1
  :nope
end

def make_bool
  $n += 1
  true
end

begin
  Integer(make_sym)
rescue TypeError => e
  puts "int_sym #{$n} #{e.message}"
end

begin
  Float(make_sym)
rescue TypeError => e
  puts "flt_sym #{$n} #{e.message}"
end

begin
  Integer(make_bool)
rescue TypeError => e
  puts "int_bool #{$n} #{e.message}"
end

begin
  Float(make_bool)
rescue TypeError => e
  puts "flt_bool #{$n} #{e.message}"
end
