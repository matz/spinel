# a program's own `block_given?` is asked from a `define_method` block
class B
  def block_given? = :custom
end
class C < B
  define_method(:probe) { block_given? }
end
p C.new.probe, C.new.probe { 1 }
