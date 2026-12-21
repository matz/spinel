class Base
  def read = 1
end

# The missing parent is nil. A second send must raise, even if the
# compiler already knows there are no further ancestors defining read.
m = Base.new.method(:read)
p m.super_method.nil?
p((m.super_method.name rescue $!.class))
p((m.super_method.original_name rescue $!.class))
p((m.super_method.receiver rescue $!.class))
p((m.super_method.unbind rescue $!.class))
p((m.super_method.super_method rescue $!.class))
p((Base.instance_method(:read).super_method.name rescue $!.class))
@missing = m.super_method
p((@missing.super_method rescue $!.class))

class Child < Base
  def read = 2
end
value = Child.new
value = 0 if ARGV.size > 99
p((p(:once); value).method(:read).super_method&.super_method&.call)
