# A public_method name only the run knows, called on a class value: the
# program's own self.public_send is not what the capture reaches.
class Base
  def self.public_send(*) = "own"
  def self.pub(a) = "pub #{a}"
end
class Other
  def self.pub(a) = "other #{a}"
end
def go(k, n) = k.public_method(n).call(1)
p go(Base, [:pub, :x][ARGV.size]), go(Other, [:pub, :x][ARGV.size])
