# A reopened == of Integer, Float, Symbol, nil, true or false answers for
# a boxed receiver (a value read out of a mixed Array) and for !=, which
# negates it.

class Integer; def ==(o) = :int_eq; end
class Float; def ==(o) = :flt_eq; end
class Symbol; def ==(o) = :sym_eq; end
class NilClass; def ==(o) = :nil_eq; end
class TrueClass; def ==(o) = :true_eq; end
class FalseClass; def ==(o) = :false_eq; end

mixed = [1, 1.5, :a, nil, true, false, "s"]
mixed.each { |v| p v == v, v == 0, v != 0 }
i, f, s, n, t, fl = mixed
p i == 2, f == 2.5, s == :b, n == 1, t == 1, fl == 1
p 1 == 1, 1 != 2, 1.5 != 2.5, :a != :b, nil != nil, true != false
