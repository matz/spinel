# define_method and define_singleton_method with no block, or with &nil, raise ArgumentError
def name_of(n) = (puts "name"; n)
class T
  def self.try
    yield
  rescue ArgumentError => e
    puts e.message
  end
  begin
    define_method(:a)
  rescue ArgumentError => e
    puts e.message
  end
  begin
    define_singleton_method(:b, &nil)
  rescue ArgumentError => e
    puts e.message
  end
  begin
    define_method("c#{name_of(1)}")
  rescue ArgumentError => e
    puts e.message
  end
  [:d, :e].each do |n|
    define_method(n)
  rescue ArgumentError => e
    puts e.message
  end
  def self.own(name, &blk) = define_singleton_method(name, &blk)
  begin
    own(:f)
  rescue ArgumentError => e
    puts e.message
  end
  own(:g) { 7 }
  def self.opt(name, &blk) = blk ? define_method(name, &blk) : define_method(name) { :none }
  opt(:h)
  opt(:i) { 2 }
  class << self
    def late = define_method(:j)
    def late_own = define_singleton_method(:k)
  end
end
p T.respond_to?(:f), T.g, T.new.h, T.new.i
T.try { T.late }
T.try { T.late_own }
T.try { T.define_singleton_method(:l) }
p T.new.respond_to?(:a), T.respond_to?(:b), T.new.respond_to?(:d)
# a value given as the block: nil raises as no block does, and false is a TypeError
class Given
  def self.take(b) = define_method(:f, &b)
  def self.take_single(b) = define_singleton_method(:g, &b)
  begin
    take(false)
  rescue ArgumentError, TypeError => e
    puts "#{e.class}: #{e.message}"
  end
  begin
    take(nil)
  rescue ArgumentError, TypeError => e
    puts "#{e.class}: #{e.message}"
  end
  begin
    take_single(false)
  rescue ArgumentError, TypeError => e
    puts "#{e.class}: #{e.message}"
  end
  begin
    take_single(nil)
  rescue ArgumentError, TypeError => e
    puts "#{e.class}: #{e.message}"
  end
  take(proc { 3 })
  take_single(proc { 4 })
end
p Given.new.f, Given.g
# a name that a loop gives
begin
  class LoopNilBlock
    @b = nil
    [:x, :y].each do |n|
      define_method(n, &@b)
    end
  end
rescue ArgumentError => e
  puts e.message
end
begin
  class LoopFalseBlock
    @b = false
    [:x, :y].each do |n|
      define_method(n, &@b)
    end
  end
rescue TypeError => e
  puts e.message
end
class LoopProcBlock
  @b = proc { 5 }
  [:x, :y].each do |n|
    define_method(n, &@b)
  end
end
p LoopProcBlock.new.x, LoopProcBlock.new.y
