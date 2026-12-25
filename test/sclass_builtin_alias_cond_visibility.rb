# A class-side alias of a builtin's class method (a Struct's [], a class's
# new) beside a visibility word under a condition, or in a block the
# singleton body calls: the word changes it only where it runs.
R = Struct.new(:x)
class << R
  1.times { alias saved [] }
  protected :saved if ARGV.size > 99
end
p R.saved(1).x

S = Struct.new(:y)
class << S
  alias kept []
  protected :kept if ARGV.size < 99
end
p((S.kept(2).y rescue $!.class))

class Box
  def initialize(v) = @v = v
  def v = @v
end
class << Box
  alias make new
  private :make if ARGV.empty?
  alias build new
  private :build unless ARGV.empty?
end
p((Box.make(3).v rescue $!.class))
p Box.build(4).v

T = Struct.new(:z)
class << T
  alias hidden []
  protected :hidden if ARGV.size < 99
end
class Q
  def self.wrap(&b) = nil
  p wrap { T.hidden(1).z }
end
