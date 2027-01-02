# ...by an alias, an alias_method or a define_method
class D
  define_method(:system) { |*a| [:dm, a] }
  def run(v) = system("echo", v)
  def all(*a) = system(*a)
end
class E
  def mine(*a) = [:mine, a]
  alias system mine
  def run(v) = system("echo", v)
end
class F
  def mine(*a) = [:f, a]
  alias_method :system, :mine
  def all(*a) = system(*a)
end
class G < F
  def more(v) = system("echo", v)
end
p D.new.run("x"), D.new.all("a", "b"), E.new.run("y"), F.new.all("c", "d"), G.new.more("z")
