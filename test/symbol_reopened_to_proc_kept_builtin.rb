# A program's Symbol#to_proc that hands on to the builtin's runs once per literal conversion.
class Symbol
  alias old to_proc
  def to_proc
    $n = ($n || 0) + 1
    old
  end
end
p ["a"].map(&:upcase), $n
