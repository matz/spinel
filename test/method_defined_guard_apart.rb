# A def under `if Regexp.method_defined?(:match?)` is the class's where the
# builtin has the method, whatever another class of the program does with a
# method of the guard's name, beside a text class_eval that may define any
# name and a send of a name only the run knows.
class Pattern
  def match?(s) = s == "x"
  alias matches? match?
  private :match?
end
module Shared
  module Makers
    def build(*args) = new(*args)
  end
  def self.included(mod)
    mod.class_eval { extend Shared::Makers }
  end
end
WORDS = %i[common inherited].freeze
Base = Class.new(Pattern)
class Base
  def match?(s) = !s.empty?
  def ask(name, *args) = self.class.send(name, *args)
  def self.label(n = 0) = "base#{n}"
end
class Length
  def initialize(re) = @re = re
  def fits?(s) = test_regexp.match?(s)
  if Regexp.method_defined?(:match?)
    def test_regexp = @re
  end
  [].each do |klass|
    klass.class_eval <<-RUBY, __FILE__, __LINE__ + 1
      def later = 1
    RUBY
  end
end
p Length.new(/a+/).fits?("caat"), Length.new(/a+/).fits?("b")
p WORDS.size, Pattern.new.matches?("x"), Base.new.match?("")
p Base.new.ask(:label), Base.new.ask(:label, 3)
