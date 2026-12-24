# A method that a class_eval block defines under a false condition does not exist.
F = ARGV.size > 5
T = ARGV.empty?

class C
  if F
    class_eval do
      def self.a = puts("a ran")
      def b = puts("b ran")
    end
  end
  if T
    class_eval do
      def self.c = puts("c ran")
    end
  end
end

begin
  C.a
rescue NoMethodError => e
  p e.name
end

begin
  C.new.b
rescue NoMethodError => e
  p e.name
end

C.c
if T
  C.c
end
p C.respond_to?(:a), C.new.respond_to?(:b), C.respond_to?(:c)

# A body that calls a definer builds as before.
TRUE_ARM = ARGV.empty?
class Maker
  if TRUE_ARM
    class_eval do
      def self.define_q = define_method(:q) { 1 }
    end
  end
end
Maker.define_q
p 1
