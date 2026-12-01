$loaded << :matcher3
class Matcher3
  def self.===(x)
    $calls << [:m3, x]
    true
  end
end
