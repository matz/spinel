# respond_to? with a name the run gives, and through a Method of it, on an
# instance of a program class below a builtin that makes the builtin's
# methods private with no def of its own.
class PNE < NameError; private :name, :receiver; end
class Quiet < StandardError; protected :message; end
n = PNE.new("m")
s = [:name, :x][ARGV.size]
p n.method(:respond_to?).call(:name), n.respond_to?(:receiver)
p n.respond_to?(s), n.respond_to?(s, true), n.method(:respond_to?).call(:name, true)
p n.respond_to?([:message, :x][ARGV.size])
q = Quiet.new("z")
m = [:message, :x][ARGV.size]
p q.respond_to?(m), q.respond_to?(m, true), q.method(:respond_to?).call(:message)
p NameError.new("k").respond_to?(s)
