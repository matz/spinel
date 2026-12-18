# A real Encoding, even through a constant alias, does not call to_str.
class Symbol
  def to_str = "UTF-8"
end
module Wrapper
  module Encoding
    UTF_8 = ::Encoding::UTF_8
  end
  p [300, "z"].first.chr(Encoding::UTF_8)
end
