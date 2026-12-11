# A method of one def whose visibility a later reopening changes: a call
# before the word meets it as it was there, a call after it as it is then.
def try
  yield
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end

class C
  def a = 1
  def b = 2
  def c = 3
end
o = C.new
p o.a
p o.b
p o.public_send(:c)

class C
  private :a
  protected :b
  private :c
end
try { p o.a }
try { p o.b }
try { p o.public_send(:c) }
p o.send(:a)

class C
  public :a, :b
end
p o.a
p o.b

# a call in a loop runs on both sides of a word
class D
  def d = 4
end
x = D.new
2.times do |i|
  try { p x.d }
  if i == 0
    class D
      private :d
    end
  end
end

# a class body's call before and after the word
class E
  def e = 5
  p new.e
  private :e
  begin
    p new.e
  rescue NoMethodError => err
    puts "NoMethodError: #{err.message}"
  end
end
