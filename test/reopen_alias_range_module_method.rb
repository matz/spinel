module Helper
  def helper = :module_helper
  def other(x) = [:other, x]
end
class Range
  include Helper
  alias h helper
  alias o2 other
  alias f first
end
p (1..2).h
p (1..2).o2(3)
p (1..2).f
p (1..2).helper
class Time
  include Helper
  alias h helper
end
p Time.at(0).h
