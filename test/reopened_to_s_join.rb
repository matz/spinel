# Array#join converts each element by its to_s, which the reopening
# redefines: the join calls it, as CRuby's does.
class Integer
  def to_s(*) = "INT"
end
p [1, 2].join(",")
