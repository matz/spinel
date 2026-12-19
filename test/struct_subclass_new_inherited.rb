# A Struct subclass's `inherited` hook runs for the Struct class its new
# makes, and for the classes below that one.
$log = []
$seen = []

class Opts < Struct
  def self.inherited(k)
    $log << :hook
    $seen << k
    super
  end

  def self.kind = :opts
end

A = Opts.new(:q)
p $log, $seen == [A]

$log.clear
B = Opts.new(:r, :s) do
  $log << :block
  def sum = r + s
end
p $log, $seen == [A, B], B.new(1, 2).sum

$log.clear
class C < A
  $log << :body
  def twice = q * 2
end
p $log, $seen.last == C, C.new(4).twice, C.kind

class Mid < Opts; end
$log.clear
D = Mid.new(:t)
p $log, $seen.last == D, D.new(5).t, D.superclass == Mid

# A class header over the call: CRuby runs the hook for the anonymous Struct
# class too, so only the last call is compared.
class E < Opts.new(:u)
  $log << :e_body
end
p $seen.last == E, $log.last, E.new(6).u

# A hook the program defines after the class is made does not run for it.
class Late < Struct; end
F = Late.new(:v)
class Late
  def self.inherited(k)
    $log << :late
    super
  end
end
$log.clear
G = Late.new(:w)
p $log, F.new(7).v, G.new(8).w

# No hook: nothing runs, and the Struct works as before.
class Plain < Struct; end
H = Plain.new(:x)
p H.new(9).x, $seen.size >= 5
