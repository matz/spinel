$loaded << :matcher5
module Ns
  class Matcher5
    @target = :hit5
    def self.===(x)
      $calls << [:m5, x]
      x == @target
    end
  end
end
