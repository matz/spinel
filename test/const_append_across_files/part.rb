LIST << 2
LIST << NUM + 1
class Part
  SIZE = NUM * 2
  def size = SIZE
end
module Words
  ALL << :second
  LAST = :last
  ALL << LAST
  def self.all = ALL + [LAST]
end
