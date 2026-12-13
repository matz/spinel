# A reopened == of a boxed Time or Range, compared with nil and with
# operands of other classes: the method answers, as in CRuby.
class Range; def ==(o) = :req; end
class Time; def ==(o) = :teq; end
b = [1..2, 0][0]
t = [Time.at(0), 0][0]
p b == 5, b == nil, b == "s", b == 1.5, b == :a
p t == 5, t == nil, t == "s", t == 1.5
p b != 5, t != 5
