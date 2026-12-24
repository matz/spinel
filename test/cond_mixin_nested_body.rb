# a conditional include, extend or prepend in a class or module body nested
# in other bodies runs where the condition says so
ON = ENV["SPINEL_NO_SUCH_VAR"].nil?
OFF = false
module M
  def m = "M"
  def who = "M+#{super}"
end
module N
  def m = "N"
  def who = "N+#{super}"
end
module E
  def e = "E"
end
module P
  def who = "P(#{super})"
end
class Base
  def who = "base"
end

module T
  module M
    def m = "T::M"
  end
  class Modifier < Base
    include ::M if ON
  end
  class Unless < Base
    include ::M unless ON
    include N unless OFF
  end
  class Else < Base
    if OFF
      include ::M
    else
      include N
    end
  end
  class Elsif < Base
    if OFF
      include ::M
    elsif ON
      include N
    else
      include ::M
    end
  end
  class Case < Base
    case ENV["SPINEL_NO_SUCH_VAR"]
    when nil then include N
    else include ::M
    end
  end
  class Extend < Base
    extend E if ON
  end
  class NoExtend < Base
    extend E if OFF
  end
  class Prepend < Base
    prepend P if ON
  end
  class NoPrepend < Base
    prepend P if OFF
  end
  class Inner < Base
    include M if ON
  end
  module Deep
    class Path < Base
      include ::T::M if ON
    end
    module Mixed
      include ::M if ON
    end
  end
end

class T::Outside < Base
  include N if ON
end
class Twice < Base
end
module T
  class Again < Base
    include ::M if ON
  end
  class Again
    include E if ON
  end
end

p T::Modifier.new.who, T::Modifier.new.m
p T::Unless.new.who, T::Unless.include?(M), T::Unless.include?(N)
p T::Else.new.who, T::Elsif.new.who, T::Case.new.who
p T::Extend.e, T::Extend.respond_to?(:e), T::NoExtend.respond_to?(:e)
p T::Prepend.new.who, T::NoPrepend.new.who
p T::Inner.new.m, T::Deep::Path.new.m
p T::Outside.new.who, T::Again.new.who, T::Again.new.e
p T::Modifier.ancestors.take(3), T::Else.ancestors.take(3)
p T::Prepend.ancestors.take(3), T::NoPrepend.ancestors.take(2)
p T::Modifier.method_defined?(:m), T::NoPrepend.method_defined?(:m)
p T::Deep::Mixed.include?(M)

module T
  class Query < Base
    p include?(M), method_defined?(:m)
    include ::M if ON
    p include?(M), method_defined?(:m)
  end
  class NoQuery < Base
    include ::M if OFF
    p include?(M), method_defined?(:m)
  end
end
p T::Query.new.who

# a super skips a module whose include did not run
module A; def who = [:A, (super rescue :none)]; end
module B; def who = [:B, (super rescue :none)]; end
class Pre
  prepend A
  include B if OFF
end
module T
  class Pre
    prepend A
    include B if OFF
  end
  class Own
    include B if OFF
    def who = [:Own, (super rescue :none)]
  end
  class Par
    include B if OFF
  end
  class Kid < Par
    def who = [:Kid, super]
  end
  class Ext
    extend B if OFF
    def self.who = [:Ext, (super rescue :none)]
  end
  class Ran
    prepend A
    include B if ON
  end
end
p Pre.new.who, T::Pre.new.who, T::Own.new.who, T::Ext.who, T::Ran.new.who
begin; T::Kid.new.who; rescue NoMethodError => e; puts e.message; end
