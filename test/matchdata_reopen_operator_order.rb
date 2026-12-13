m = /a/.match("a")
class MatchData
  def ==(other)
    true
  end
end
p(m != nil)
p(m === nil)
p(m&.!=(nil))
class MatchData
  def !=(other)
    :ne
  end
  def ===(other)
    :case
  end
end
p(m != nil)
p(m === nil)
