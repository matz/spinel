# A scan block that runs the program's code (an interpolation calling a
# to_s, a helper) and so changes the subject under the scan raises "string
# modified" as CRuby does, for a subject held by a global or an instance
# variable, whatever the pattern; one that rebinds the variable to another
# String changes nothing and the scan goes on.
$s = +"ab ab ab"
class O
  def to_s
    $s << "Z"
    "o"
  end
end
O_ = O.new
def t
  yield
  puts "no error"
rescue RuntimeError => e
  p e.message
end
def grow = $s << "Y"
t { $s.scan({ k: /ab/, j: [] }[:k]) { |m| x = "#{O_}" } }
$s = +"ab ab ab"
t { $s.scan("ab") { |m| grow } }
$s = +"ab ab ab"
t { $s.scan([/ab/, 1][0]) { |m| grow } }
$s = +"ab ab ab"
n = 0
t { $s.scan("ab") { |m| n += 1; $s = +"q" } }
p n, $s
class Holder
  def initialize = @s = +"cd cd"
  def bump = @s << "X"
  def run
    r = []
    @s.scan("cd") { |m| r << m; bump }
    r
  rescue RuntimeError => e
    e.message
  end
end
p Holder.new.run
k = 0
$s = +"ab ab"
t { $s.scan("ab") { |m| k += m.size } }
p k
