# `m::Type` with m a value, where classes in several scopes are named Type
# and m has none: the program's const_missing answers for the classes that
# have it.
class Type; end
module M
  class A; class Type; end; end
  class B; class Type; end; end
  class Own
    def self.const_missing(name) = "#{self}/#{name}"
  end
  class Plain; end
  module Alone
    def self.const_missing(name) = [:alone, name]
  end
end
class Kid < M::Own; end
class With; include M::Alone; end
module Finder
  def const_missing(name) = [:found, name]
end
class Extended; extend Finder; end

def tr(x) = x
def try(m)
  p m::Type
rescue NameError => e
  puts e.message
end

[M::A, M::Own, Kid, M::Plain, M::Alone, With, Extended].each { |m| try(m) }
p tr(M::Own)::Type, tr(M::B)::Type
p defined?(tr(M::Own)::Type)
