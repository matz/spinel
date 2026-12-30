# define_singleton_method on self with the body as an argument
class Serializer
  def scope = 7

  def go(name, body = -> { scope }) = define_singleton_method(name, body)
end
o = Serializer.new
p o.go(:current_user), o.current_user
p o.go("other", proc { |a = 1| a + scope }), o.other, o.other(3)
o.go(:again, o.method(:scope))
p o.again, o.singleton_methods.sort, Serializer.new.respond_to?(:current_user)
define_singleton_method(:top, -> { :main })
p top
begin
  o.go(:bad, 5)
rescue TypeError => e
  puts e.message
end
class Local
  def define_singleton_method(name, body) = [name, body.call]
  def apply = define_singleton_method(:x, -> { 8 })
end
p Local.new.apply
class Hidden
  undef_method :define_singleton_method
  def apply = define_singleton_method(:x, -> { 8 })
end
begin
  Hidden.new.apply
rescue NoMethodError => e
  p e.name
end
