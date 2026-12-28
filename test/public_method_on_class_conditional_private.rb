# public_method on a class asks a conditional `private` or `protected` of its
# singleton class where the call runs, and the NameError of a refusal decided
# there names the class as its receiver.
class Shift
  class << self
    def a = 1
    private :a if ARGV.size == 0
  end
end
class Pcm
  def self.a = 2
  private_class_method :a if ARGV.size == 0
end
class Block
  class << self
    def a = 3
    if ARGV.size == 0
      private :a
    end
  end
end
class Skipped
  class << self
    def a = 4
    private :a if ARGV.size == 1
  end
end
class Pro
  class << self
    def a = 5
    protected :a if ARGV.size == 0
  end
end
class Sub < Pro; end
class Inst
  def a = 6
  private :a if ARGV.size == 0
end
class Redef
  def a = 7
  if ARGV.size == 0
    private def a = 8
  end
end
class Other
  def a = 9
end

def show
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
  p e.receiver
end

show { Shift.public_method(:a).call }
show { Pcm.public_method(:a).call }
show { Block.public_method(:a).call }
show { Skipped.public_method(:a).call }
show { Pro.public_method(:a).call }
show { Sub.public_method(:a).call }
show { Shift.method(:a).call }
show { Inst.new.public_method(:a).call }
show { Redef.new.public_method(:a).call }
boxed = [Inst.new, 1][ARGV.size]
show { boxed.public_method(:a).call }
two = [Inst.new, Other.new][ARGV.size]
show { two.public_method(:a).call }
