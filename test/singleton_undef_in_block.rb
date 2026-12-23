# A class method undef_method removed in its singleton stops a call in a block a method of the program's yields to.
class C
  def self.zed=(v)
    puts "ran"
  end
  def self.zed = 1
  def self.early = 2
  def self.late = 3
end
def t
  p yield
rescue NoMethodError => e
  puts e.message.lines.first
end

t { C.zed }
class << C; undef_method :zed=, :zed; end
t { C.zed = 1 }
t { C.zed }
t { (C.zed = 2; 3) }

# a block that runs before the undef still calls the method
t { C.early }
class << C; undef_method :early; end
t { C.early }

# a later def answers a block kept until after it
class << C; undef_method :late; end
def keep(&blk) = blk
k = keep { C.late }
def C.late = 4
p k.call

# a class's own `name`, never called on the class itself where a subclass reads it
class N
  class << self
    def name = @name
  end
  @name = "nm"
  class << self; private :name; end
end
class M < N; end
begin
  p M.name
rescue NoMethodError
  puts "private"
end
class R
  class << self
    def name = @name
  end
  @name = "r"
end
class Q < R; end
p Q.name
