# A class's macro runs where its call stands: in a begin, as a case's subject,
# as an argument, and with its super under a condition the run decides

# in a begin with a rescue
class P0
  def self.f(n) = (puts "f #{n}"; attr_accessor n; n)
  def self.g(n)
    raise ArgumentError, "bad #{n}" if n == :bad
    define_method("m_#{n}") { n }
  end
  def self.attr_reader(*n) = (puts "r #{n}"; super)
  begin
    f :a
    g :x
    attr_reader :q
  rescue ArgumentError => e
    p e.message
  end
end
p P0.instance_methods(false).sort, P0.private_instance_methods(false).sort

# a case's subject and an argument
class P1
  def self.f(n) = (puts "f #{n}"; attr_accessor n; n)
  def self.g(n)
    raise ArgumentError, "bad #{n}" if n == :bad
    define_method("m_#{n}") { n }
  end
  def self.attr_reader(*n) = (puts "r #{n}"; super)
  case (q = f(:v))
  when nil then puts "nil"
  when :v then puts "v"
  end
  p q
  p f(:arg)
end
p P1.instance_methods(false).sort, P1.private_instance_methods(false).sort

# an argument, an element, a receiver, a condition
class P2
  def self.attr_reader(*n) = (puts "r #{n}"; super)
  def self.field(n)
    attr_accessor n
    [n, 1]
  end
  p attr_reader(:a, :b)
  p 1, field(:c)
  x = [attr_reader(:d), field(:e)]
  p x
  attr_reader(:g).each { |m| p m }
  if attr_reader(:h) then puts "yes" end
  @names = attr_reader(:i)
  NAMES = attr_reader(:j)
  p @names, NAMES
end
p P2.instance_methods(false).sort, P2.private_instance_methods(false)

# super under a condition
class P3
  def self.attr_accessor(*n)
    super if ENV["NOPE"].nil?
    puts "A #{n}"
  end
  def self.attr_reader(*n)
    super unless ENV["NOPE"].nil?
    puts "R #{n}"
    n
  end
  attr_accessor :z
  p attr_reader(:q)
  begin
    private attr_accessor :w
  rescue TypeError => e
    p e.message
  end
end
b = P3.new
b.z = 1
p b.z, b.respond_to?(:q), b.respond_to?(:w)
p P3.instance_methods(false).sort

# a word given names of an earlier opening by a constant outside
OUTER = %i[a b]
class Twice
  def a = 1
  def b = 2
end
class Twice
  private(*OUTER)
end
p Twice.private_instance_methods(false).sort
