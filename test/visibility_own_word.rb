# a class's own private gets what the program wrote, a list's members one by
# one from an each
class C
  def a = 1
  def self.private(*x) = p(x)
  [:a].each { |m| private m }
  N = [:a]
  private N
end
