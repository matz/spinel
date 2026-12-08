# A return in the block given to a method the program defines in Range leaves the method around the call, whatever
# the Range holds.
class Range
  def ends
    yield self.begin
    yield self.end
    :done
  end
end
def by_str = ("a".."c").ends { |v| return v }
def by_int = (1..3).ends { |v| return v }
def by_str_second = ("a".."c").ends { |v| return v if v == "c" }
def by_str_break = ("a".."c").ends { |v| break v }
def by_str_next = ("a".."c").ends { |v| next v }
p by_str, by_int, by_str_second, by_str_break, by_str_next
