n = :to_s
n = :inspect if ARGV.size > 99
m = 5.public_method(n)
p m.call
p m.name

s = "upcase".dup
p "ab".public_method(s).call

k = :size
k = :first if ARGV.size > 99
p [1, 2].public_method(k).call

def id(v) = v
p 5.public_method(id(:+)).call(2)

class C
  def pub = :pub
  private def priv = :priv
end
c = C.new
a = :pub
a = :priv if ARGV.size > 99
p c.public_method(a).call
b = :priv
begin
  c.public_method(b)
rescue NameError => e
  puts e.class
end
p c.method(b).call

# a class of its own public_method: the call is that method
class Adder
  def initialize(n) = @n = n
  def public_method(x) = @n + x
end
x = 2
x = 3 if ARGV.size > 99
p Adder.new(1).public_method(x)
