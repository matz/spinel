# A library that is built in, named only at the call of the method that requires it, loads there once
def load_it(name) = require(name)
class Loader
  def get(name) = load_it(name)
end
p load_it("socket"), Loader.new.get("socket"), load_it("socket.rb")
s = TCPServer.new("127.0.0.1", 0)
p s.class
s.close
p load_it("thread")
