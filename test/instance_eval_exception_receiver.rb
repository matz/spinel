# A receiverless call in an instance_eval / instance_exec block on an
# exception names the exception's method, as CRuby's does

class Foo
  attr_reader :name
  def initialize(n) = @name = n
end
p Foo.new("f").name
e = NameError.new("boom", :zz)
p e.instance_exec(2) { |n| [message * n, name] }
p e.instance_eval { |x| x.equal?(self) }
p e.instance_eval { self.class }
p e.instance_eval { @nothing }
p e.instance_eval { backtrace }
p e.instance_eval { full_message rescue 1 }.class
k = KeyError.new("k", receiver: {a: 1}, key: :b)
p k.instance_eval { [key, receiver] }
s = StopIteration.new("s")
p s.instance_eval { result }
begin
  [].fetch(3)
rescue IndexError => err
  p err.instance_eval { message }
end
x = [NameError.new("boom", :zz), Foo.new("x")][ARGV.size]
p x.instance_eval { name }
