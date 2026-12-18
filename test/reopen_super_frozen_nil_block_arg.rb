class Range
  def frozen? = super(&nil)
end
p((1..2).dup.frozen?)
p((1..2).frozen?)
