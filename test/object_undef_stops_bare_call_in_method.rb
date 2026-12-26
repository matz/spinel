# After `undef hi` in class Object, a bare call of the top-level def in an
# instance method raises NameError (NoMethodError with parens or self.), and
# the message names self's class. A subclass's attr_reader still answers.
def hi(x = 1) = :defined
class Object; undef hi; end
class Foo
  def a = hi
  def b = hi()
  def c = self.hi
  def d = hi(puts("arg"))
  def e = [1].map { hi rescue :in_block }
end
class Baz < Foo; end
f = Foo.new
%i[a b c d].each do |m|
  begin
    f.send(m)
  rescue NameError => e
    puts "#{e.class}: #{e.message}"
  end
end
begin
  Baz.new.a
rescue NameError => e
  puts e.message
end
p f.e
class A2; def call = hi; end
class B2 < A2; attr_reader :hi; end
p((B2.new.call rescue :gone))
p((A2.new.call rescue :gone))

# An operand call names self too, and Kernel.format is Kernel's own function.
class Object; undef_method :format; end
p Kernel.format("%03d", 7)
class Opnd
  def call = 1 + hi
end
begin
  Opnd.new.call
rescue NameError => e
  puts e.message
  p e.receiver.class
end
