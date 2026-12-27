# a constant that takes one of several classes by a fixed condition is that class
module Detector
  def on_jruby? = RUBY_ENGINE == "jruby"
  def on_truffle? = RUBY_ENGINE == "truffleruby"
  def on_other? = !on_jruby? && !on_truffle?
end

module Lib
  extend Detector

  module Flags
    module_function

    def fast? = defined?(RUBY_VERSION) && Lib.on_other?
  end
end

module Lib
  class Native
    def kind = "native"
  end
  class Portable
    def kind = "portable"
  end

  Object.class_eval { def helper_of_the_test = 1 }

  Impl = if RUBY_VERSION >= "3.2"
    Portable
  else
    require "no_such_library"
    Native
  end

  Chosen = case
           when Lib.on_jruby?
             require "no_such_library"
             Native
           when Lib.on_truffle?
             Native
           when Lib.on_other? && Flags.fast?
             PICKS = 1
             Portable
           else
             Native
           end

  Nested = if Lib.on_jruby?
    Portable
  elsif Lib.on_other?
    case
    when Lib.on_truffle? then Portable
    else Native
    end
  end

  Last = case
         when Lib.on_jruby? then Native
         else
           NOTED = 2
           Portable
         end

  class A < Impl; end
  class B < Chosen
    def kind = "b of #{super}"
  end
  class C < Nested; end
end

p Lib::Impl, Lib::Chosen, Lib::Nested, Lib::PICKS, Lib::Last, Lib::NOTED
p Lib::A.superclass, Lib::B.superclass, Lib::C.superclass
p Lib::A.new.kind, Lib::B.new.kind, Lib::C.new.kind
p Lib::B.ancestors.take(2)
p Lib::A.new.is_a?(Lib::Impl), Lib::Chosen.new.class
