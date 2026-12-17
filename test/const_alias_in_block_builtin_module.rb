# A constant set to a builtin module in an iterator's block (`1.times { RM = Math }`) is that module where it is
# read after the block ran, in a method body too; a read before any write raises NameError.
def early(z) = (RM.sqrt(z) rescue $!.class)
p early(1)
1.times do RM = Math end
p RM.sqrt(25)
p RM
p RM::PI
p early(16)

module Geo
  1.times do RealMath = Math end
  def self.root(z) = RealMath.sqrt(z)
end
p Geo.root(49)

[1].each { RF = File }
p RF.basename("a/b.rb")

0.times do NeverMath = Math end
p((NeverMath.sqrt(4) rescue $!.class))
c = [1].empty?
if c then CondMath = Math end
p((CondMath.sqrt(4) rescue $!.class))
0.times do NeverFile = File end
p((NeverFile.basename("a/b") rescue $!.class))
