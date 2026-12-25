# A module prepended to NilClass: a class test of a MatchData asks it, and a
# guard by one of its names still builds.
module My
  def my = 1
end
class NilClass
  prepend My
end

found = "z".match(/z/)
missed = "z".match(/q/)
[found, missed].size.times do
  case found
  when My then p 1
  else p 2
  end
  case missed
  when My then p 3
  else p 4
  end
end
p missed.is_a?(My), My === missed, found.is_a?(My)
p(found.respond_to?(:my) ? found.my : 0)
