# respond_to? on a rescued exception, asked ahead of the body that hides,
# shows or adds the method
class StandardError
  private def tag = 1
  private def note = 1
  private def mark = 1
end
class Shown < StandardError
  def tag = 2
  def note = 2
end
class Under < Shown
end
module N
  class E < RuntimeError
  end
end
def ask(k)
  raise k, "x"
rescue StandardError => e
  p [e.respond_to?(:tag), e.respond_to?(:note), e.respond_to?(:tag) ? 1 : 0]
end
ask(Shown)
ask(Under)
class Shown
  private :tag
  undef_method :note
end

# a body that shows the method where it is private
class N::E
  public :mark if private_method_defined?(:mark)
end
begin
  raise N::E, "x"
rescue => e
  p e.respond_to?(:mark)
end

# with a second argument, ahead of the body that adds the method
def added(k)
  raise k, "x"
rescue StandardError => e
  p [e.respond_to?(:later, true), e.respond_to?(:later, false)]
end
added(StandardError)
added(KeyError)
class StandardError
  def later = 1
end
