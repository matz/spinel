# A singleton method on a builtin module or class (Math, Comparable, File) defined after a call that ran before it.
def root = Math.sqrt(4)
def base = File.basename("/a/b")
def cmp = Comparable.zz
p root, base, (cmp rescue $!.class)

module Math
  def self.sqrt(x) = :own_sqrt
end
class File
  def self.basename(*) = :own_basename
end
module Comparable
  def self.zz = :zz
end
p root, base, cmp

# defined under a condition: the call before it, and where it did not run, the builtin's
def sq = Math.hypot(3, 4)
p sq
if ARGV.empty?
  module Math
    def self.hypot(*) = :own_hypot
  end
end
p sq
