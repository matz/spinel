# A guard on a builtin class's own method (`if Regexp.method_defined?(:match?)`)
# is answered where the class body runs, though the program sends names the run
# gives, a hook extends the class a module is included in, and a table holds a
# hook's name as data. The branch not taken defines a singleton method on a
# Regexp, which only a branch that never runs may do.
class Hider
  def a = 1
  def b = 2
  def self.hide(*names) = private(*names)
  hide :a
end

def poke(obj, name, *args) = obj.public_send(name, *args)
list = [1]
poke(list, :push, 2)
p list

module Shared
  module ClassMethods
    def shared? = true
  end

  def self.included(mod)
    mod.class_eval do
      extend Shared::ClassMethods
    end
  end
end

class Base
  include Shared
end
p Base.shared?

SCRIPTS = %i[arabic inherited included latin].freeze
p SCRIPTS.size, SCRIPTS[1]

class MatchLength
  def initialize(source) = @source = source
  def to_re = @source

  def include?(text) = test_regexp.match?(text)

  private

  if Regexp.method_defined?(:match?)
    def test_regexp
      @test_regexp ||= /^#{to_re}$/
    end
  else
    def test_regexp
      @test_regexp ||= /^#{to_re}$/.tap { |r| def r.match?(s); !!match(s) end }
    end
  end
end

class Unmatched
  unless String.method_defined?(:upcase)
    def shout(s) = s
  else
    def shout(s) = s.upcase
  end
end

m = MatchLength.new("ab+")
p m.include?("abb"), m.include?("ba")
p MatchLength.private_method_defined?(:test_regexp)
p Unmatched.new.shout("x")
begin
  Hider.new.a
rescue NoMethodError => e
  puts e.message
end
