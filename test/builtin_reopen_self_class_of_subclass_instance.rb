class String
  def s? = instance_of?(String)
  def sc = self.class
end
class Hash
  def h? = instance_of?(Hash)
  def c = self.class
  def extractable_options? = instance_of?(Hash)
end
class Array
  def a? = instance_of?(Array)
  def c = self.class
  def extract_options!
    if last.is_a?(Hash) && last.extractable_options?
      pop
    else
      {}
    end
  end
end
class S < String; end
class H < Hash; end
class A < Array; end

p S.new.s?, "x".s?, S.new("y").sc, "y".sc
p H.new.h?, {}.h?, H.new.c, {a: 1}.c
p A.new.a?, [].a?, A.new.c, [1].c
p [1, {a: 1}].extract_options!
p [1, H.new].extract_options!
