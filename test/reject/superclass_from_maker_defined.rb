# A superclass that a method call returns. The block asks defined? of a parameter.
module D
  def self.make(k)
    Class.new { define_method(:x) { defined?(k) } }
  end
end
class S < D.make(String); end
p S.new.x
