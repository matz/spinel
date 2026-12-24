module M
  def x = __method__
  alias_method :n, :x
  module_function :n
end
p M.n
