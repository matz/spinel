# A class method of the class's own named as a visibility word (private,
# public, protected, private_class_method) is what the word in the body
# calls: no visibility changes, and its arguments and result are its own.
class S
  def self.private(name) = puts("own")
  def m = 1
  private :m
end
p S.new.m

class S2
  def self.saved = 1
  def self.private_class_method; super; end
  begin
    private_class_method :saved
  rescue ArgumentError => e
    p e.class
  end
end
p S2.saved

class T
  def self.public(*a) = p(a)
  def self.protected(n) = (p [:prot, n]; :r)
  private
  def m = 1
  public :m
  x = protected :m
  p x
end
p T.new.respond_to?(:m)

class U
  def self.private(*a) = super
  def m = 1
  private :m
end
p U.new.respond_to?(:m)

class V
  def self.private(*a) = (p a.size; nil)
  private def m = 1
  private
  def n = 2
end
p V.new.m
p V.new.respond_to?(:n)

class W
  def m = 1
  private :m
  def self.private(n) = p(n)
  public :m
  private :m
end
p W.new.respond_to?(:m)
