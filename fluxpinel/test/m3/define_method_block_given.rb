# block_given? of Kernel, given to a class by define_method
class D < BasicObject
  define_method(:block_given?, ::Kernel.instance_method(:block_given?))
  def call(&b) = block_given? ? :yes : :no
end
p D.new.call { }
p D.new.call
