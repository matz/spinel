# A Kernel call that is a parameter's default, on main, where the method is undefined later: the call that leaves the parameter
# out asks for it as any other call does.
def self.f(x = Integer("7")) = x

p f

class << self
  undef_method :Integer
end

begin
  p f
rescue NoMethodError
  puts "missing"
end

# (an argument the call computes runs once, and before the method is asked for)
def self.arg
  puts "arg"
  "8"
end

def self.g(x = Float(arg)) = x

p g

class << self
  undef_method :Float
end

p g(9)
begin
  p g
rescue NoMethodError
  puts "missing"
end
