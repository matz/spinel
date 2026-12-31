module Extra
  def extra = :extra
end
module Second
  def extra = :second
end
class Wrapped
  def extend(*mods) = [:extend, super.equal?(self), extra]
  def define_singleton_method(name, *args, &block) = [:define, super]
end

w = Wrapped.new
p w.extend(Extra, Second), w.extend(Second)
p w.define_singleton_method(:one) { 1 }, w.one
p w.define_singleton_method(:two, -> { 2 }), w.two
begin
  w.extend
rescue ArgumentError => e
  p e.message
end
