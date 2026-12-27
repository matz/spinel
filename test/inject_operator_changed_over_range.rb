# A fold of a Range reads the operator once, though a step changes it.
class Integer
  def +(x)
    $op = :-
    x
  end
end
$op = :+
p((1..3).inject($op))
