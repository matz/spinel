# an alias a module makes comes over to a class that includes the module
# under a condition, and only when the include runs
module Esc
  def un(s) = s + "!"
  alias un2 un
end
class K
  include Esc if ARGV.empty?
  extend Esc
end
p K.un("a")
p K.new.un2("b")
p K.new.respond_to?(:un2)

# an alias of an alias
module Chain
  def base = :base
  alias mid base
  alias top mid
end
class C
  if ARGV.empty?
    include Chain
  end
end
p C.new.top, C.new.mid

# an include that does not run brings no alias
module Off
  def o = :o
  alias o2 o
end
class D
  include Off if ARGV.size > 5
end
begin
  D.new.o2
rescue NoMethodError => e
  puts e.message
end
p D.new.respond_to?(:o2)

# the alias keeps the body it was made of, not a later class's override
module Keep
  def k = :module
  alias k2 k
end
class E
  include Keep unless ARGV.size > 5
  def k = :class
end
p E.new.k, E.new.k2

# an unconditional includer of the same module still has the alias
class F
  include Esc
end
p F.new.un2("f")
