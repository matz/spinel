# a Range subclass beside a lazy the program gives Enumerator
class Enumerator
  def lazy = [:mine]
end
class R < Range; end
p R.new(1, 3).lazy.to_a
p R.new(1, 3).lazy.map { |x| x * 2 }.to_a
p [1, 2].each.lazy
