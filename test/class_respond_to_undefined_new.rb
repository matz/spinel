# A builtin class that undefines a Class method on its own side (Integer,
# Float, Symbol, nil's, true's and false's classes have no new; Rational and
# Complex no new and no allocate) answers false to respond_to? of it.
p Integer.respond_to?(:new), Float.respond_to?(:new), Symbol.respond_to?(:new), NilClass.respond_to?(:new)
p String.respond_to?(:new), Array.respond_to?(:new), Object.respond_to?(:new)
p TrueClass.respond_to?(:new), FalseClass.respond_to?(:new), Rational.respond_to?(:new), Complex.respond_to?(:new)
p Comparable.respond_to?(:new), Kernel.respond_to?(:new), Module.respond_to?(:new)
p Integer.respond_to?(:sqrt), Integer.respond_to?(:allocate), Float.respond_to?(:allocate)
p Rational.respond_to?(:allocate), Complex.respond_to?(:allocate), Integer.respond_to?(:superclass)

class Widget; end
k = Integer
p k.respond_to?(:new)
k = Float
p k.respond_to?(:new)
k = Widget
p k.respond_to?(:new)

def makes?(klass) = klass.respond_to?(:new)
p makes?(Integer), makes?(Widget), makes?(Symbol), makes?(String)

names = %w[new allocate superclass]
names.each do |n|
  p [n, Integer.respond_to?(n), String.respond_to?(n), Rational.respond_to?(n)]
end
c = Integer
names.each { |n| p c.respond_to?(n.to_sym) }
