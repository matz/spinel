# Integer#== asks the exception for its own == (CRuby answers true here).
class My < StandardError
  def ==(o) = true
end
begin
  raise My
rescue => e
  p(1 == e)
end
