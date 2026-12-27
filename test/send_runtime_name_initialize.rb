# A send by a name the run gives can reach a private initialize the program
# spells as a literal, as CRuby's send does; so can a literal send of
# initialize as the program's last statement, whose value nothing reads.
class Box
  def initialize(v) = @v = v
  def v = @v
end
class Flag
  def initialize(previous = @flag)
    p previous
    @flag = :set
  end
  def flag = @flag
end
f = Flag.allocate
f.__send__(Box.new(:initialize).v)
p f.flag
names = [:initialize, :flag]
f.send(names[ARGV.size])
Flag.allocate.send(:initialize)
