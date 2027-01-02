# A computed method name is only known once the class body has run the loop.
# The first attr makes a writer. The second must call the new method.
class C
  class_eval 'attr :x, true'
  %w[attr].each { |n| class_eval "def self.#{n}(*a); p a; end" }
  class_eval 'attr :y, true'
end
c = C.new
c.x = 7
p c.x, c.respond_to?(:y), c.respond_to?(:y=)
