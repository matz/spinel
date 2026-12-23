# A class method defined again (a version of it), inherited by a subclass,
# reads and writes the class-level instance variable of the class it is
# called on, in each version: a program class's own `def self.show`, and a
# `class Class` reopening's `def show`, also beside a def that never runs,
# here under a bare `if` (its arms are each class's copies: a subclass's
# reads its own class ivar, where it read another class's).
class V
  def self.show = p(@sm)
  def self.bump = (@n = (@n || 0) + 1)
end
class W < V; end
class X < W; end
W.instance_variable_set(:@sm, 7)
V.instance_variable_set(:@sm, 8)
W.show
V.show
class V
  def self.show = p([@sm])
  def self.bump = (@n = (@n || 0) + 10)
end
W.show
V.show
X.show
p W.bump, W.bump, V.bump, X.bump
class Class
  def peek = p(@pk)
end
class P; end
class Q < P; end
Q.instance_variable_set(:@pk, 1)
P.instance_variable_set(:@pk, 2)
Q.peek
P.peek
class Class
  if ARGV.size > 99 then def peek() = 1 end
end
Q.peek
