module M
  attr_reader "to_i"
  module_function
  attr "to_s"
  attr_reader :to_f
end

class C
  include M
  def initialize
    @to_i = 7
    @to_f = 1.5
  end
  def read_priv = to_f
end

p M.to_s
p M.respond_to?(:to_f)
c = C.new
p c.to_i
p c.read_priv
