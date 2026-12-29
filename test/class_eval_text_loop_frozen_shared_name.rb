# A loop over a frozen list of names, `MODES.each { |m| class_eval "..." }`, beside another
# module's constant of the same name that the program changes.
module Rounding
  MODES = [0, 3]
  def self.set(v) = MODES[1] = v
  def self.get = MODES[1]
end
module Registry
  def self.add(name, value) = Registry.const_set(name, value)
end
class Quantifier
  MODES = %i[greedy lazy].freeze
  attr_reader :mode
  def initialize(mode) = @mode = mode
  MODES.each do |mode|
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      def #{mode}?
        mode.equal?(:#{mode})
      end
    RUBY
  end
  alias :reluctant? :lazy?
  def self.modes = MODES
end
Rounding.set(7)
p Rounding.get
q = Quantifier.new(:lazy)
p q.greedy?, q.lazy?, q.reluctant?, Quantifier.modes
p Quantifier.new(:greedy).greedy?
begin
  Quantifier.modes << :other
rescue FrozenError => e
  puts e.message
end
Registry.add(:Late, 1) if ARGV.size > 5
