# A class method calls the class's own define_method with a block of its own: the super there hands the block on, and the
# block reads the class method's arguments.
class Plain
  def self.define_method(name, &b)
    puts "own #{name}"
    super
  end
  def self.make(n)
    define_method(n) { n }
  end
  make :zed
  make :yy
end
p Plain.new.zed, Plain.new.yy
class Adds
  def self.define_method(name, &b)
    puts "own #{name}"
    super
  end
  def self.make(n, v)
    define_method(n) { |x| x + v }
  end
  make :zed, 3
end
p Adds.new.zed(2)
class Kept
  def self.define_method(name, &b)
    puts "kept #{name}"
    super(name, &b)
  end
  def self.pair(n, v)
    define_method(n) { v }
    define_method(:"#{n}?") { !v.nil? }
  end
  pair :one, 1
  pair :two, nil
end
k = Kept.new
p k.one, k.one?, k.two, k.two?
