# A class method whose default yields, `def self.read(x = yield(7))`, called
# on a class value only the run time knows: the default yields to the block
# the call hands the method, through a Method too.
class Source
  def self.read(x = yield(7)) = [self, x]
  def self.pull(x = yield(7)) = [self, x]
  def self.tag(t = yield(name)) = t
end
class Other < Source
end
k = Source
k = nil if ARGV.size > 99
r = k.method(:read)
p r.to_proc.call { |v| [v] }
p r.call { |v| v * 2 }
p k.method(:read).call(5) { |v| v + 1 }
p k.pull { |v| v + 1 }
READ = k.method(:read)
def run(&b)
  p READ.to_proc.call(&b)
end
run { |v| [v] }
[Source, Other].each { |c| p c.method(:tag).call { |n| n.downcase } }
[Source, Other].each { |c| p c.tag { |n| n.upcase } }
begin
  r.call
rescue LocalJumpError => e
  p e.message
end
