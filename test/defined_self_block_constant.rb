class D
  1.times { DC = 4 }
  def self.g = defined? self::DC
end
p D.g

class Timed
  def self.check = defined? self::VALUE
  p check
  1.times { VALUE = nil }
  p check
end

class Skipped
  0.times { MISSING = 5 }
  def check = defined? self.class::MISSING
end
p Skipped.new.check
