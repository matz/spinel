require_relative "b"
require_relative "d"
class A1
  include Reqs
end
class B1 < A1
  prepend Pre
  def z = "z"
end
