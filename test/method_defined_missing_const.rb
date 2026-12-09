# method_defined? and its kin on a constant the program never defines: the
# constant's NameError, where the line runs
def try
  yield
rescue NameError => e
  puts e.message
end

def arg
  puts "never"
  :x
end

def patch
  return if Nope::Lua.private_method_defined?(:x)
  puts "never"
end

try { patch }
try { p Nope.method_defined?(:x) }
try { p Nope.public_method_defined?("x") }
try { p Nope.protected_method_defined?(:x, false) }
try { p Nope.private_method_defined?(arg) }
try { p Comparable::Nope.method_defined?(:x) }
try { x = Nope.method_defined?(:x) ? 1 : 2; p x }
try { p(!::Nope.instance_methods.empty?) }

# one that is there answers as before
module There
  def x = 1
  private def y = 2
end
p There.method_defined?(:x), There.private_method_defined?(:y), There.method_defined?(:y)
