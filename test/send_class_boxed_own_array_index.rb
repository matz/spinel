# The class a send boxes to tell it at run time is not read through the program's own Array#[]
class Array
  alias old_get []
  def [](*a)
    puts "user []"
    old_get(*a)
  end
end
class Base
  def self.pair(a) = [name, a]
  def settings = self.class
end
class Other
  def settings = self.class
end
def pair(a) = [:top, a]
def pick(i) = i == 0 ? Base.new.settings : Other.new.settings
s = pick(ARGV.size)
p s.send(:pair, 1)
t = pick(ARGV.size + 1)
p t.send(:pair, 2)
