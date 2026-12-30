# A superclass constant that each branch of an if gives another class: which
# one the class is under is known only when the program runs.
class Fast; def hi = :fast; end
class Slow; def hi = :slow; end
if ARGV.empty?
  Impl = Fast
else
  Impl = Slow
end
class User < Impl; end
p User.superclass, User.new.hi
