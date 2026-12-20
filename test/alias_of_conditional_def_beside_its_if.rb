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

# the alias keeps its source's visibility, not the section's it stands in
class VisK
  if ARGV.empty?
    def h = 1
  else
    def h = 2
  end
  private
  alias saved h
  alias_method :saved2, :h
  def h = 3
end
p VisK.new.saved
p VisK.new.saved2
class VisJ
  if ARGV.empty?
    def g = 1
  end
  private :g
  alias sg g
  def g = 5
end
begin; p VisJ.new.sg; rescue NoMethodError => e; puts e.message; end
p VisJ.private_method_defined?(:sg)
class VisL
  private
  if ARGV.empty?
    def m = 7
  end
  public
  alias pm m
  def m = 8
end
begin; p VisL.new.pm; rescue NoMethodError => e; puts e.message; end
p VisL.new.send(:pm)

# an alias of a conditional initialize is private, as initialize is
class InitAlias
  if ARGV.empty?
    def initialize; @a = 1; end
  else
    def initialize; @a = 2; end
  end
  alias init2 initialize
end
p InitAlias.private_method_defined?(:init2)
begin
  InitAlias.new.init2
  p :called
rescue NoMethodError => e
  p e.class
end
