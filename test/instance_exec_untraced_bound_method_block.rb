# A block kept in an Array and run by instance_exec calls a method of the bound
# object and gives it a block. In that inner block self, a call of the
# object's method and an ivar are the bound object's, not main's.
class Ex
  attr_reader :seen

  def initialize = (@tag = "tag"; @seen = [])
  def nest(label, &block) = "own #{label} " + block.call.to_s
  def twice = [yield(1), yield(2)]
  def through(&block) = twice(&block)
  def keep(&block) = (@kept = block; nil)
  def run = @kept.call
  def only = "only"
  def both = "own both"
  def add(n) = n + 1

  private

  def hidden = "hidden"
end

def both = "top both"

BLOCKS = []
def it(&block) = BLOCKS << block

it { nest("a") { self.class } }
it { nest("a") { only } }
it { nest("a") { both } }
it { nest("a") { @tag } }
it { nest("a") { hidden } }
it { nest("a") { nest("b") { only } } }
it { nest("a") { [1, 2].map { |n| add(n) } } }
it { twice { |n| add(n) } }
it { through { |n| "#{n} #{self.class} #{only}" } }
it { twice { |n| @seen = [n, *@seen] }; seen }
it { x = 5; nest("a") { x += add(x) }; x }
it { keep { "#{only} #{both} #{self.class}" }; run }

BLOCKS.each { |b| p Ex.new.instance_exec(&b) }
ex = Ex.new
p BLOCKS.map { |b| ex.instance_exec(&b) }.size, ex.seen
p BLOCKS[8].call rescue puts "#{$!.class}"
