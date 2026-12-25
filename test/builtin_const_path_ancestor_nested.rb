class Base
  module Encoding
    US_ASCII = :mine
  end
end
class Sub < Base
  def f = Encoding::US_ASCII
end
p Sub.new.f
