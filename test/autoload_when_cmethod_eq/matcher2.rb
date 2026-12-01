$loaded << :matcher2
class Matcher2
  @target = :hit2
  def self.===(x)
    $calls << [:m2, x]
    x == @target
  end
end
