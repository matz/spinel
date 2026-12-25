# A Hash key that is a call no method answers: the lookup raises NoMethodError,
# as CRuby's does, whatever class of key the Hash holds.
def try
  yield
  puts "no error"
rescue NoMethodError => e
  puts e.message
end

n = 5
counts = {1 => 2}
try { counts[n.fileno] = 3 }
try { counts.delete(n.fileno) }
try { puts counts[n.fileno] }
try { puts counts.key?(n.fileno) }
try { puts counts.fetch(n.fileno, 0) }
try { counts[n.fileno] += 1 }

names = {1 => "a"}
try { names[n.fileno] = "b" }
try { names.delete(n.fileno) }
try { puts names[n.fileno] }

ages = {"ann" => 3}
try { ages[n.fileno] = 1 }
try { ages.delete(n.fileno) }
try { puts ages[n.fileno] }
try { puts ages.key?(n.fileno) }

flags = {on: 1}
try { flags[n.fileno] = 1 }
try { flags.delete(n.fileno) }
try { puts flags[n.fileno] }
p counts, names, ages, flags

# One that nothing calls still has to compile
class Listener
  def initialize = @ios = {}

  def listen(server)
    @server = server
    @ios[server.fileno] = server
  end

  def unlisten
    @ios.delete(@server.fileno) if @server
  end
end
p Listener.new.unlisten
