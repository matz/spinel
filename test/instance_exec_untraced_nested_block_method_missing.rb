# A nested block uses the self of the stored block that created it.
class Example
  def method_missing(name, *args) = name == :list ? [1, 2] : super
  def respond_to_missing?(name, priv = false) = name == :list || super
  def run(&block) = block.call
  def capture(&block) = block
end
class Plain; end
class Other
  def method_missing(name, *args) = name == :list ? [3] : super
end

BLOCKS = []
def it(&block) = BLOCKS << block
it { [1].map { list.size } }
it { Example.new.run { list.size } }
it { [1].map { absent } }

example = Example.new
BLOCKS.each do |block|
  p example.instance_exec(&block)
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end
[Plain.new, nil].each do |obj|
  obj ? obj.instance_exec(&BLOCKS.first) : BLOCKS.first.call
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end

# A saved inner block can also be rebound a second time.
it { capture { list.size } }
inner = example.instance_exec(&BLOCKS.last)
p inner.call
p Other.new.instance_exec(&inner)
