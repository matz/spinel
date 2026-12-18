module M
  def [](*) = :module
  undef []
end
class Array
  extend M
  class << self
    alias saved_aref []
  end
end
p Array.saved_aref(1,2)

Row = Struct.new(:value)
class << Row
  include M
  alias saved []
end
p Row.saved(42).value

begin
  class Array
    class << self
      prepend M
      alias blocked []
    end
  end
rescue NameError
  p :blocked
end
