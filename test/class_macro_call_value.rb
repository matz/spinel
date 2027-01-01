# What a class macro answers, read where it is called: the macro defines
# methods by a name it computes.
class Maker
  def self.make(name)
    puts "making #{name}"
    define_method(name) { name }
    name
  end
  def self.names(*list)
    list.each { |n| define_method(n) { n.to_s } }
    list
  end
  # (define_method answers the name)
  def self.plain(name)
    define_method(name) { 1 }
  end
  def self.checked(name)
    return nil if name == :skip
    define_method(name) { true }
    true
  end

  FIRST = make(:a)
  puts "between"
  SECOND = make(:b)
  LIST = names(:c, :d)
  @last = plain(:e)
  DONE = checked(:f)
  SKIPPED = checked(:skip)
  p make(:g)

  def self.last = @last
end
p Maker::FIRST, Maker::SECOND, Maker::LIST, Maker.last, Maker::DONE, Maker::SKIPPED
m = Maker.new
p m.a, m.b, m.c, m.d, m.e, m.f, m.g, m.respond_to?(:skip)

# as a visibility word's argument, around a def too
class Memo
  def self.memoize(name)
    raw = instance_method(name)
    define_method(name) do |*args|
      @memo ||= {}
      @memo.fetch([name, args]) { |key| @memo[key] = raw.bind_call(self, *args) }
    end
    name
  end
  def self.loud(name)
    old = :"quiet_#{name}"
    alias_method old, name
    define_method(name) { send(old).upcase }
    name
  end
  def self.both(*list)
    list.each { |n| define_method(n) { n } }
    list
  end

  memoize def cube(x)
    puts "cube"
    x * x * x
  end
  private memoize def square(x)
    puts "square"
    x * x
  end
  def hello = "hello"
  protected loud(:hello)
  private both(:left, :right)
  def run(other) = [square(3), square(3), other.hello, left, right]
end
o = Memo.new
p o.cube(2), o.cube(2), o.run(Memo.new)
%i[square hello left right].each do |name|
  o.public_send(name)
rescue NoMethodError => e
  puts e.message[/private|protected/]
end
