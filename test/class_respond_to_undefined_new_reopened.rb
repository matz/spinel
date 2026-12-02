# A program's reopening of Integer keeps CRuby's undefined Integer.new:
# respond_to?(:new) stays false beside the class methods the reopening adds,
# and a reopening that defines new itself answers true.
class Integer
  def self.twice(x) = x * 2
end
class Float
  def self.new(x) = x.to_f
end
class Widget; end

p Integer.respond_to?(:new), Integer.respond_to?(:twice), Integer.respond_to?(:allocate)
p Float.respond_to?(:new), Float.new(3)

def makes?(klass) = klass.respond_to?(:new)
p makes?(Integer), makes?(Widget), makes?(Symbol), makes?(Float)

k = rand < 2 ? Integer : String
p k.respond_to?(:new)
