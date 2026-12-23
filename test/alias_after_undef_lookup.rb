# Where the lookup of an alias's original meets an undef first, and where
# something ahead of the undef still has the name.

# in a module, and a class including it with a method of its own
module Undoes
  def m = :m
  undef m
  begin
    alias n m
  rescue NameError => e
    puts e.message
  end
end
class HasOwn
  include Undoes
  def m = :own
  alias o m
end
p HasOwn.new.o, HasOwn.new.respond_to?(:n)

# an included module's undef, ahead of the superclass's method
class Super
  def m = :super
end
class Includer < Super
  include Undoes
  begin
    alias k m
  rescue NameError => e
    puts e.message
  end
end
p Includer.new.respond_to?(:k)

# a reopening: none before the new def, there after it
class Reopened
  def m = 1
  undef m
end
class Reopened
  begin
    alias n m
  rescue NameError => e
    puts e.message
  end
  def m = 2
  alias n m
end
p Reopened.new.n

# the failed alias leaves a method of the new name as it was
class Keeps
  def n = :old
  def m = 1
  undef m
  begin
    alias n m
  rescue NameError => e
    puts e.message
  end
end
p Keeps.new.n

# a prepended module is ahead of the class's undef
module Ahead
  def m = :ahead
end
class Prepends
  def m = 1
  undef m
  prepend Ahead
  alias n m
end
p Prepends.new.n

# an accessor, and builtins undefined together
class Mixed
  attr_reader :v
  undef v
  begin
    alias w v
  rescue NameError => e
    puts e.message
  end
  undef_method :hash, :inspect
  begin
    alias i inspect
  rescue NameError => e
    puts e.message
  end
  begin
    alias_method "h", "hash"
  rescue NameError => e
    puts e.message
  end
end
