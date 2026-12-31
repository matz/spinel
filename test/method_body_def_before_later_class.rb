# A def a method's body makes counts from that method's first run, also where a class opened later has a method that
# defines a name the runtime calls by itself (inspect, to_s, hash).
class Fns
  def self.setup = Fns.class_eval { def zonk(*a) = :made }
  def ask = (zonk(1) rescue :none)
end
fns = Fns.new
p fns.ask
Fns.setup
p fns.ask
class Text
  def self.setup
    Text.class_eval { def inspect = "<mine>" }
  end
  def self.more
    def to_s = "text"
    def hash = 1
  end
end
Text.setup
Text.more
p Text.new
puts Text.new
