# spinel: reject-subclass: comparing a number with a value of class Exception, for which the program defines ==, is not supported
# Array#count of Integers asks the exception for its own == (CRuby answers 2
# here): the search would not, so it is refused.
class My < StandardError
  def ==(o) = true
end
begin
  raise My
rescue => e
  p [1, 2].count(e)
end
