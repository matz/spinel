# Conversion runs after the RHS, which can restore the missing method.
class Suffix
  def to_str = "old"
  undef_method :to_str
end

$text = "pre"
$text += begin
  class Suffix
    def to_str = "new"
  end
  Suffix.new
end
p $text
