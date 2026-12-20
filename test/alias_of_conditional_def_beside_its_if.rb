# An alias of a name a def under `if` made, written after that `if` in the
# same body, binds the method the name has where the alias runs: a later
# def of the name does not change what the alias answers.

class K
  if ARGV.empty? then def h = 1 end
  alias saved h
  def h = 2
end
p K.new.saved, K.new.h

class Args
  if ARGV.empty?
    def add(a, b = 10) = a + b
  end
  alias_method :plus, :add
  def add(a, b = 10) = a - b
end
p Args.new.plus(1), Args.new.plus(1, 2), Args.new.add(1)

class Three
  if ARGV.size > 5
    def m = :never
  elsif ARGV.empty?
    def m = :first
  end
  alias old m
  def m = :last
end
p Three.new.old, Three.new.m

if ARGV.empty? then def top = :t1 end
alias top_saved top
def top = :t2
p top_saved, top

module Mix
  if ARGV.empty? then def w = :m1 end
  alias_method :w_saved, :w
  def w = :m2
end
class UsesMix
  include Mix
end
p UsesMix.new.w_saved, UsesMix.new.w
