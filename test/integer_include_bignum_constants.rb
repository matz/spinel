LIMIT = 30
module Plural
  LIMIT = 10
  private_constant :LIMIT
  def big? = self > LIMIT
  def limit = LIMIT

  module Words
    LIMIT = 100
    def many? = self > LIMIT
    def threshold = LIMIT
  end
end

class Integer
  include Plural
  include Plural::Words
end

[12, 2**70, -(2**70), "x"].each do |n|
  p n.big?, n.limit, n.many?, n.threshold if n.is_a?(Integer)
end
p (2**70).limit
