# A class value's `!=` chooses the receiver class's own `!=` when it has one,
# otherwise negates its own `==`, otherwise compares by identity. A class's
# own `!=` keeps its return value, and other classes' results do not change
# because another class defines one.
class Plain; end

$calls = []
class EqNil
  def self.==(o)
    $calls << [:eq_nil, o]
    nil
  end
end
class EqFalse
  def self.==(o)
    $calls << [:eq_false, o]
    false
  end
end
class EqSym
  def self.==(o)
    $calls << [:eq_sym, o]
    :yes
  end
end
class NeNil
  def self.!=(o)
    $calls << [:ne_nil, o]
    nil
  end
end
class NeFalse
  def self.!=(o)
    $calls << [:ne_false, o]
    false
  end
end
class NeSym
  def self.!=(o)
    $calls << [:ne_sym, o]
    :ne
  end
end
class NeZero
  def self.!=(o)
    $calls << [:ne_zero, o]
    0
  end
end
class Both
  def self.==(o)
    $calls << [:both_eq, o]
    true
  end
  def self.!=(o)
    $calls << [:both_ne, o]
    :both
  end
end
class IEqNil
  def self.==(o)
    $calls << [:ieq_nil, o]
    nil
  end
end
class CEqNil < IEqNil; end
class INeSym
  def self.!=(o)
    $calls << [:ine_sym, o]
    :ine
  end
end
class CNeSym < INeSym; end

p Plain != :a
p Plain != Plain
p Plain == :a
p Plain == Plain

p EqNil != :a
p EqNil != EqNil
p EqFalse != :a
p EqSym != :a
p EqSym != EqSym

p NeNil != :a
p NeFalse != :a
p NeSym != :a
p NeZero != :a
p Both != :a
p Both != Both

p CEqNil != :a
p CEqNil != CEqNil
p CNeSym != :a
p CNeSym != CNeSym

x = EqSym
y = CEqNil
p [x != :a, y != :a, Plain == :a, Plain == Plain]

def ne(a, b) = a != b
def eq(a, b) = a == b
p [ne(Plain, :a), ne(EqNil, :a), ne(EqSym, :a), ne(NeNil, :a), ne(NeSym, :b), ne(NeZero, :b)]
p [ne(Plain, Plain), ne(EqSym, EqSym), ne(NeSym, NeSym), ne(CEqNil, CEqNil), ne(Both, Both)]
p [eq(Plain, Plain), eq(Plain, :a), eq(Plain, CEqNil)]
p [eq(NeSym, :a), eq(NeSym, NeSym)]

[Plain, EqNil, EqFalse, EqSym, NeNil, NeFalse, NeSym, NeZero, Both, CEqNil, CNeSym].each do |k|
  p [k != :a, k != k]
end
[Plain, CNeSym].each do |k|
  p [k == :a, k == k]
end

$calls.clear
p EqSym != :a
p $calls.dup
$calls.clear
p NeSym != :a
p $calls.dup
$calls.clear
[EqSym, NeSym, Plain].each { |k| p k != :a }
p $calls.dup
p EqSym != :a
p $calls.dup
