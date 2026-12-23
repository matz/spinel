class << File
  alias_method :join_without, :join
  def join(*a) = "w:" + join_without(*a)
end
p File.join("a", "b"), File.join("a"), File.join, File.join_without("x", ["y", "z"])
class File
  class << self
    alias join_old join
  end
end
p File.join_old("a", "b")
