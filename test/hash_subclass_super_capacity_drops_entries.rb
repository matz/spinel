class Hh < Hash
  def initialize; self[:x] = 1; super(capacity: 10); end
end
p Hh.new
