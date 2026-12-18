# A writer named to public_send or send with a splat for its value, as a
# statement, on a receiver held boxed or of a class with subclasses that
# define the writer: the arm checks the count and stores the one element.
class Resp
  attr_accessor :body
end

class Row
  attr_accessor :body
end

o = ARGV.empty? ? Resp.new : Row.new
Row.new.body = 1
args = ["x"]
o.public_send(:body=, *args)
p o.body
mixed = [ARGV.empty? ? 2 : "y"]
o.send(:body=, *mixed)
p o.body
[[], ["a", "b"]].each do |bad|
  begin
    o.public_send(:body=, *bad)
  rescue ArgumentError => e
    p e.message
  end
end
p o.body

class Base
end
class Left < Base
  attr_accessor :v
end
class Right < Base
  attr_accessor :v
end
b = ARGV.empty? ? Left.new : Right.new
Right.new.v = 1
b.public_send(:v=, *args)
p b.v
r = o.public_send(:body=, *["z"])
p r
