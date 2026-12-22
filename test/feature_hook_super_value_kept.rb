module Feature
  def self.append_features(base)
    puts "append_features #{base}"
    x = super
    p x
    x
  end
  def self.prepend_features(base)
    puts "prepend_features #{base}"
    y = super(base)
    p y.equal?(self)
    y
  end
end

class A
  include Feature
end
class B
  prepend Feature
end
p A.include?(Feature), B.ancestors.first
p A.ancestors.include?(Feature)
