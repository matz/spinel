$loaded << :matcher4
class Matcher4
  @target = :pat4
  def self.===(x)
    $calls << [:m4, x]
    x == @target
  end
end
