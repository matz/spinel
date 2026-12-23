# A class whose methods come from method_missing. The interpreter runs the
# define_method, so a send of the class with a name of the run asks the
# interpreter first: the compiled part does not see the new method. A
# method that the interpreter did not define stays with the compiled send.

class Dyn
  def initialize(base) = @base = base

  def twice(x) = x * 2

  def method_missing(name, *args)
    if name.to_s.start_with?("add_")
      step = name.to_s.delete_prefix("add_").to_i
      self.class.define_method(name) { |x| @base + x + step }
      return send(name, *args)
    end
    super
  end

  def respond_to_missing?(name, all = false) = name.to_s.start_with?("add_") || super

  # a method with a Symbol parameter: the interpreter does not call it
  def pick(kind) = kind == :a ? "A" : "other"

  def relay(name, a) = send(name, a)

  # sends that stay compiled: on more than one line, a public_send, and a
  # name that is a literal
  def wide(name, a)
    send(name,
         a)
  end

  def open(name) = public_send(name, 3)

  def fixed(x) = send(:twice, x)

  private

  def hid(x) = x - 1
end

# a private method of Object
def helper(x) = "top #{x}"

d = Dyn.new(10)
p d.add_1(5), d.add_1(6), d.add_20(1)
p d.relay(:add_1, 1), d.relay(:twice, 4), d.relay("add_3", 0)
p d.relay(:pick, :a), d.relay(:hid, 5), d.relay(:helper, 1)
p d.wide(:add_1, 2), d.open(:twice), d.open("add_2"), d.fixed(7)
p Dyn.new(100).add_1(0)
begin
  d.relay(:nothing, 1)
rescue NoMethodError => e
  puts e.class
end
