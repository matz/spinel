# `p yield` where one block reads a private constant through its scope
# (a NameError) and another returns a value
class P
  A = 1
  private_constant :A
end

def try
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end

try { 5 }
try { P::A }
try { "s" }
try { P::A }
