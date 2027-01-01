# `if Regexp.method_defined?(:match?)` in a class body is answered where the
# program also sets a constant of a name the run gives: no such const_set
# makes a class the program writes stand for Regexp.
class Hide
  def self.hide(names) = private(*names)
  def hidden; end
  hide([:hidden])
end
class Proto
  def self.param(name, val)
    module_eval(<<-End, __FILE__, __LINE__ + 1)
      def #{name}; #{val}; end
    End
  end
end
module Shared
  module Made; def made = "made"; end
  def self.included(mod)
    mod.class_eval do
      extend Made
      attr_accessor :type
    end
  end
end
class Base; include Shared; end
p Base.made

module Look
  def self.reg(name, klass) = const_set(name, klass)
end
name = ARGV[0] || "V1_2"
Look.reg(name, Base)
p Look.const_get(name).equal?(Base)

class Runner; def go(o, n, v) = o.send(n, v); end
a = [1]
Runner.new.go(a, ARGV[1] || "push", 2)
p a

class Regexp
  class Len
    def initialize(re) = @re = re
    def include?(s) = test_it.match?(s)
    private
    attr_accessor :re
    if Regexp.method_defined?(:match?)
      def test_it
        @test_it ||= /^#{re}$/
      end
    else
      def test_it
        @test_it ||= /^#{re}$/.tap { |r| def r.match?(s); !!match(s) end }
      end
    end
  end
end
p Regexp::Len.new("a+").include?("aa"), Regexp::Len.new("a+").include?("ab")

class Other
  unless Regexp.method_defined?(:no_such_method)
    def other = "absent"
  end
end
p Other.new.other
