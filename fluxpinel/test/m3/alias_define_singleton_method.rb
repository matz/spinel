# An alias of define_singleton_method defines the method, with a block or a
# Proc (the ostruct gem calls define_singleton_method! so).
class Bag
  alias_method :define_singleton_method!, :define_singleton_method
  alias own_extend extend

  def add(name, &body)
    define_singleton_method!(name, &body)
  end
end

b = Bag.new
p b.add(:two) { 2 }
p b.two
getter = proc { :got }
p b.define_singleton_method!(:get, getter)
p b.get
p b.singleton_methods.sort
p Bag.new.respond_to?(:two)
b.freeze
begin
  b.add(:three) { 3 }
rescue FrozenError => e
  puts e.class
end
