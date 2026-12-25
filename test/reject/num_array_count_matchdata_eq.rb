# spinel: reject-subclass: comparing a number with a value of class MatchData, for which the program defines ==, is not supported
# The search asks the needle for its own ==, as Integer#== does (CRuby
# answers 1 here).
class MatchData
  def ==(o) = o == 2
end
p [2].count(/a/.match("a"))
