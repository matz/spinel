# The same through a module's path, and through a constant that holds it: by
# name the constant was the class of its last write.
class Fast; def hi = :fast; end
class Slow; def hi = :slow; end
module Lib
  Impl = Fast if ARGV.empty?
  Impl = Slow unless ARGV.empty?
end
Held = Lib::Impl
class User < Held; end
p User.superclass, User.new.hi
