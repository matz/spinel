# A def in a class_eval's block in a method has versions (from where the
# block runs) also where the program sends a computed name, as Minitest
# runs each test: such a send on an object no module is (self in an
# instance method, `X.new`, a literal, a local holding one) cannot be
# Module's remove_const or const_set, so the class constant stays bound.
class Target; end

class Case
  def test_patch
    Target.class_eval do
      def tag(n) = (n == :bar)
    end
    p Target.new.tag(:bar)
  ensure
    Target.class_eval do
      def tag(n) = false
    end
  end

  def test_other = p(:other)

  def run_all
    %i[test_other test_patch].each { |name| send(name) }
  end
end

Case.new.run_all
p Target.new.tag(:bar)
c = Case.new
%i[test_patch].each { |name| c.send(name) }
p 12.send([:to_s].first), "ab".public_send([:upcase].first)
