# A method of the object an untraced instance_exec binds, called in an iterator's block: the
# object's class has a method_missing, which might take the iterator's name.
NUMBERS = [1, 2]
class Example
  def initialize(name) = @name = name
  def expect(value = nil, &block) = "#{@name}: #{block ? block.call : value}"
  def list = "own list"
  def whose = "own #{self.class}"
  def total_of(*values) = "#{@name} total #{values.sum}"
  def title = "title of #{@name}"
  def method_missing(name, *args) = name == :total ? 40 : super
  def respond_to_missing?(name, all = false) = name == :total || super

  private

  def hidden(value) = "hidden #{value} of #{@name}"
end
class Plain
  def expect(value = nil, &block) = "plain #{block ? block.call : value}"
end
def list = "top-level list"
def total_of(*values) = "top-level total #{values.sum}"
def whose = "top-level #{self.class}"
def hidden(value) = "top-level hidden #{value}"
EXAMPLES = []
def it(&block) = EXAMPLES << block

it { NUMBERS.map { |n| expect(n) } }
it { local = NUMBERS; local.map { |n| expect(n) } }
it { NUMBERS.length.times.map { |n| expect(n) } }
it { NUMBERS.map { |n| NUMBERS.map { |m| expect(n * m) } } }
it { NUMBERS.map { |n| expect { n + 1 } } }
it { [3, 4].map { |n| NUMBERS.map { |m| expect(n * m) } } }
it { [3, 4].map { |n| NUMBERS.map { |m| [@name, total, expect(n * m)] } } }
it { NUMBERS.map { |n| "#{title} #{n}" } }
it { hidden(1) }
it { NUMBERS.map { |n| expect(total + n) } }
it { NUMBERS.map { |n| "#{@name} #{expect(n)}" } }
it { NUMBERS.map { |n| send(:expect, n) } }
it { NUMBERS.map { respond_to?(:expect) } }
# a top-level def has the name too: an object without a method of its own reaches it
it { list }
it { total_of(1, 2) }
it { whose }
it { NUMBERS.map { whose } }
it { NUMBERS.map { |n| "#{list} #{n}" } }
it { NUMBERS.map { |n| total_of(n, total_of(n).length) } }

EXAMPLES.each { |block| p Example.new("a").instance_exec(&block) }
(EXAMPLES.first(5) + EXAMPLES.last(6)).each { |block| p Plain.new.instance_exec(&block) }
EXAMPLES.last(6).each { |block| p block.call }
begin
  EXAMPLES[0].call
rescue NoMethodError => e
  puts e.message
end
