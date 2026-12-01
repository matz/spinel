$loaded << :matcher1
class Matcher1
  @target = :hit1
  def self.===(x)
    $calls << [:m1, x]
    x == @target
  end
end
