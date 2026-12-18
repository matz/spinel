# A block kept where no trace follows it (an Array a method appends its
# &block to, an Array literal, a global set in a block) and run by
# instance_exec on another object: a variable-like call that no method
# defines reaches that object's method_missing, as a spec DSL's `let` does.
class Example
  def initialize(lets) = (@lets = lets; @memo = {})
  def ok = "ok"

  def method_missing(name, *args)
    return args.first * 2 if name == :twice
    return super unless @lets.key?(name)
    @memo[name] ||= instance_exec(&@lets[name])
  end

  def respond_to_missing?(name, priv = false) = @lets.key?(name) || super
end

EXAMPLES = []
def it(desc, &body) = EXAMPLES << [desc, body]

it("let") { list.size }
it("with argument") { twice(5) }
it("memo") { list.equal?(list) }
it("method") { "#{ok} #{list.first}" }
it("ivar") { @memo.keys.inspect }
it("miss") { nope }

ex = Example.new({ list: proc { [1, 2, 3] } })
EXAMPLES.each do |desc, body|
  puts "#{desc}: #{ex.instance_exec(&body)}"
rescue NameError => e
  puts "#{desc}: #{e.class}: #{e.message}"
end

# (on an object with no hook, and called as written: NameError for its self)
class Plain; end
[Plain.new, nil].each do |o|
  o ? o.instance_exec(&EXAMPLES[0][1]) : EXAMPLES[0][1].call
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end

blocks = [proc { list.last }]
puts "literal: #{ex.instance_exec(&blocks[0])}"

def wrap = yield
wrap { $kept = proc { list.sum } }
puts "global: #{ex.instance_exec(&$kept)}"

# Only the singleton that answers hi bypasses the class's hook.
class Solo
  def method_missing(name, *args) = [:mm, name]
end
one = Solo.new
def one.hi = 5
two = Solo.new
def two.other = 42
it("singleton") { hi }
[one, two, Solo.new].each { |obj| p obj.instance_exec(&EXAMPLES.last[1]) }
