# How often one element asks a program's NilClass#== where nil is the pattern of a quantifier.
$n = 0
class NilClass
  def ==(o) = ($n += 1; o.nil? || o == 0)
end
p [nil, 0, 1].one?(nil), $n; $n = 0
p [0, 1].any?(nil), $n; $n = 0
p [1, 2].none?(nil), $n; $n = 0
p [0, nil].all?(nil), $n
