# The arguments of new that an exception class keeps in its fields.
e = NameError.new("m", :nm, receiver: 5)
p e.message, e.name, e.receiver
e = NameError.new("m")
p e.name, (e.receiver rescue $!.message)
p NameError.new(nil, :q).message, NameError.new.name

e = NoMethodError.new("m", :nm)
p e.name, e.args, e.private_call?
e = NoMethodError.new("m", :nm, [1, 2], true)
p e.args, e.private_call?
p NoMethodError.new("m", :nm, receiver: 9).receiver

class MyNE < NameError; end
e = MyNE.new("x", :y)
p e.name, e.class

# each call of initialize sets every field
class Later < NoMethodError
  def initialize
    super("m", :a, [1], true)
    super("n", :b)
  end
end
e = Later.new
p e.message, e.name, e.args, e.private_call?

begin
  raise NameError.new("boom", :zz)
rescue NameError => e
  p e.message, e.name
end

e = UncaughtThrowError.new(:t, 5, "m")
p e.tag, e.value, e.message
p UncaughtThrowError.new(:t, 5, "x %p y").message
begin
  throw :nope
rescue UncaughtThrowError => e
  p e.tag, e.value, e.message
end

e = KeyError.new("k", receiver: { a: 1 }, key: :b)
p e.receiver, e.key

# too many arguments
[-> { NameError.new("m", :a, :b) }, -> { NoMethodError.new("m", :a, [], false, 1) },
 -> { UncaughtThrowError.new(:t) }, -> { StopIteration.new("a", "b") },
 -> { KeyError.new("a", "b") }].each do |f|
  begin
    f.call
  rescue ArgumentError => e
    p e.message
  end
end

# allocate of an exception class
p StandardError.allocate.message
