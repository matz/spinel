# ...and one the program defines inside the builtin class is the one held.
class Enumerator
  class Mine
    def n = 2
  end
end
class Mine
  def n = 1
end
M = Enumerator::Mine
p M, M.new.n, M === Mine.new, M === Enumerator::Mine.new, Mine === M.new
