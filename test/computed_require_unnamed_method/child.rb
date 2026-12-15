class Child < Base
  alias hi2 hi
  alias_method :bye2, :bye
  def hi = "child hi"
end
