# Beside a NilClass#===, a literal `case` asks each label: a number's ===
# asks the == of a nil subject. Ahead of the def the labels are looked up.
def kind(x) = (case x when 1, nil then :a else :n end)
def float(x) = (case x when 2.5 then :a when 3 then :c else :n end)
def found(list)
  z = list.find { |v| v > 5 }
  case z
  when 3 then :three
  when 1 then :one
  else :n
  end
end
def show = p([kind(nil), kind(:none), kind(1), kind(3), float(nil), float(2.5), float(3), found([1, 2]), found([7, 8])])

show
class NilClass
  def ==(other) = other == 1 || other == 2.5
  def ===(other) = other == :none
end
show
