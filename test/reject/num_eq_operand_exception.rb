# spinel: reject-subclass: comparing a number with a value of class Exception, for which the program defines ==, is not supported
# Integer#== asks the exception for its own == (CRuby answers true here).
class My < StandardError
  def ==(o) = true
end
begin
  raise My
rescue => e
  p(1 == e)
end
