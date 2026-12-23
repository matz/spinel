module Props
  def self.names = constants.sort
  SEEN = names
  n = 0
  while n < 1
    n += 1
    COUNT = 3
  end
  AFTER = names
end
module Lookup
  def self.const_missing(name) = nil
end
p Props::SEEN, Props::AFTER
class Tally
  def self.all = constants.sort
  FIRST = all
  i = 0
  until i == 2
    i += 1
    LIMIT = i if i == 1
  end
  p FIRST, all
end
