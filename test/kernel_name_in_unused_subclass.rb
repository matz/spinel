# A bare call of a Kernel function runs Kernel's where only a subclass that
# the running code never names defines a method of that name.
class Report
  def text = format("%d", 1)
  def number = Integer("4") + 1
  def list = Array(3)
  def half = Float("0.5")
  def pause = sleep(0)
  def seed = srand(5).class
  def say = puts("said")
  def shown = print("shown\n").inspect
  def caught = catch(:out) { throw :out, "caught" }
  def looped = loop { break 3 }
  def failed
    raise "failed"
  rescue => e
    e.message
  end
  def kept
    @kept = format("%03d", 7)
    @kept.size
  end
  def self.title = format("%s!", "title")
end

class Unused < Report
  def format(a, b) = 5
  def Integer(x) = "own"
  def Array(*) = nil
  def Float(x) = nil
  def sleep(*) = nil
  def srand(n) = nil
  def puts(*) = 5
  def print(*) = "own"
  def catch(tag) = 6
  def loop = nil
  def raise(*) = 7
  def self.format(*) = nil
end

r = Report.new
p r.text, r.number, r.list, r.half, r.pause, r.seed
p r.say, r.shown, r.caught, r.looped, r.failed, r.kept
p Report.title

# the same where a class is named, and an object of it runs its own
class Base
  def text = format("%d", 1)
end
class Used < Base
  def format(a, b) = [a, b]
end
p Base.new.text, Used.new.text

# a module's method, in a class with such a subclass
module Label
  def label = sprintf("%05d", 42)
end
class Tagged
  include Label
end
class Hidden < Tagged
  def sprintf(*) = nil
end
p Tagged.new.label
