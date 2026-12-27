# a write that takes no argument raises the ArgumentError of its call by print and puts to a reassigned $stdout
require 'stringio'
class S0 < StringIO
  def write = 0
end
class O0
  def write = 0
end
class K0
  def write(a:) = 0
end
def try(io)
  old = $stdout
  $stdout = io
  begin
    yield
    r = "none"
  rescue ArgumentError, NoMethodError => e
    r = "#{e.class}: #{e.message}"
  ensure
    $stdout = old
  end
  puts r
end
def pr(*a) = print(*a)
def pu(*a) = puts(*a)
s = S0.new
try(s) { pr("a") }
p s.string
try(O0.new) { pr("a") }
try(O0.new) { pu("a") }
try(O0.new) { print("a") }
try(K0.new) { pr("a") }
