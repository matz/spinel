# A bare call in a block that instance_exec runs later reaches a top-level def
# from an object without the method, where another class keeps the method
# private or protected, or the call holds a block.
class Ex
  def method_missing(name, *args) = super
  def respond_to_missing?(name, all = false) = super
  def each_item(&block) = [1].map(&block)
  def nest(label, &block) = "own #{label} #{block.call}"

  def add(other) = other.guarded(1)

  private

  def secret = "own"
  def pair(a, b: 0) = [:own, a, b]

  protected

  def guarded(n) = n + 1
end

class Plain; end

def secret = "top"
def pair(a, b: 0) = [:top, a, b]
def guarded(n) = n * 100
def each_item(&block) = [2, 3].map(&block)
def nest(label, &block) = "top #{label} #{block.call}"

BLOCKS = []
def it(&block) = BLOCKS << block

it { secret }
it { [1].map { secret } }
it { [1].map { pair(4, b: 5) } }
it { [1].map { |n| guarded(n) } }
it { each_item { |n| n + 1 } }
it { [1].map { |m| each_item { |n| n + m } } }
it do
  seen = 0
  each_item do |n|
    next 0 if n == 2
    seen += n
  end
  seen
end
it { nest("a") { 1 } }
it { [7].map { |n| nest("in") { n } } }

[Ex, Plain].each do |k|
  BLOCKS.each { |b| p k.new.instance_exec(&b) }
end
p secret, pair(1), guarded(2), each_item { |n| n }, nest("main") { 1 }
p Ex.new.add(Ex.new)
BLOCKS.each { |b| p b.call }
