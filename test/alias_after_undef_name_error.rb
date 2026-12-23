# An alias or alias_method of a name the class undefined raises NameError
# where it runs, as CRuby's lookup stops at the undef, though a builtin or a
# superclass behind it has the name; the alias makes no method.
class P
  undef ==
  begin
    alias eql? ==
  rescue NameError => e
    puts "#{e.class}: #{e.message} (#{e.name.inspect})"
  end
end
p P.new.eql?(P.new)

class S
  undef_method :==
  begin
    alias_method :same, :==
  rescue NameError => e
    puts "#{e.class}: #{e.message}"
  end
  undef to_s
  begin
    alias str to_s
  rescue NameError => e
    puts "#{e.class}: #{e.message}"
  end
  def foo = 1
  undef foo
  begin
    alias bar foo
  rescue NameError => e
    puts "#{e.class}: #{e.message}"
  end
end
p S.new.respond_to?(:same), S.new.respond_to?(:str), S.new.respond_to?(:bar)

# a superclass's undef stops the subclass's alias too
class Base
  def hello = :base
  undef hello
end
class Sub < Base
  begin
    alias greet hello
  rescue NameError => e
    puts "#{e.class}: #{e.message}"
  end
end
p Sub.new.respond_to?(:greet)

# a remove_method is no undef: the lookup goes on to the superclass
class Up
  def hi = :up
end
class Down < Up
  def hi = :down
  remove_method :hi
  alias hey hi
end
p Down.new.hey

# an undef under a condition that did not run, and a def after the undef
class Cond
  def m = :m
  undef m if false
  alias n m
  def k = :k
  undef k
  def k = :k2
  alias j k
end
p Cond.new.n, Cond.new.j
