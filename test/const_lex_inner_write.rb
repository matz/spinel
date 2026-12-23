class Target; end

module Outer
  class Target; end

  module Untaken
    class User
      def run = Target.name
    end
    Target = Class.new if ENV["SPINEL_NO_SUCH_VAR"]
  end

  module Taken
    class User
      def run = Target.name
    end
    Target = Class.new if ENV["PATH"]
  end

  module Top
    class User
      def run = Plain.name
    end
    Plain = Class.new if ENV["SPINEL_NO_SUCH_VAR"]
  end
end

class Plain; end

puts Outer::Untaken::User.new.run
puts Outer::Taken::User.new.run
puts Outer::Top::User.new.run

def go
  require_relative "fixtures/const_lex_inner_write/inner"
  Outer::Inner::User.new.run
end

module Outer
  class Target; end
end
puts go

module Vals
  I = :outer_i
  S = "outer_s"
  A = [:outer_a]
  F = "outer_f".freeze

  module Taken
    I = 1 if ENV["PATH"]
    S = "inner_s" if ENV["PATH"]
    A = [1, 2] if ENV["PATH"]
    F = "inner_f".freeze if ENV["PATH"]
    def self.read = [I, S, A, F]
    READ = [I, S, A, F]
  end

  module Untaken
    I = 1 if ENV["SPINEL_NO_SUCH_VAR"]
    S = "inner_s" if ENV["SPINEL_NO_SUCH_VAR"]
    A = [1, 2] if ENV["SPINEL_NO_SUCH_VAR"]
    F = "inner_f".freeze if ENV["SPINEL_NO_SUCH_VAR"]
    def self.read = [I, S, A, F]
    READ = [I, S, A, F]
  end
end

p Vals::Taken.read, Vals::Taken::READ
p Vals::Untaken.read, Vals::Untaken::READ

# an inner constant written as nil, a parameter's default, and defined?
module Nl
  T = 5
  module In
    T = nil if ENV["PATH"]
    p T, T.class, defined?(T)
  end
end
module Pd
  T = 5
  module In
    T = 7 if ARGV.size > 9
    def self.run(x = T) = x
    p run, defined?(T), T
  end
end
