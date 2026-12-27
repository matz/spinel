# raise of a constant which holds an exception class through a value: the value's class is raised, with its own
# initialize, and not a class of the constant's name
def pick(a) = a[0]
def t
  yield
rescue => e
  puts "#{e.class}: #{e.message} #{e.cause.inspect}"
end

E = pick([ArgumentError, 3])
t { raise E, "x" }
t { raise E }
t { raise E.new("n") }
t { raise E, "c", cause: TypeError.new("why") }
t { raise E, "c", cause: nil }
begin
  raise E, "y"
rescue E => z
  p z.message
end

module M
  F = pick([TypeError, 1])
  def self.go = raise(F, "in M")
end
t { M.go }
t { raise M::F, "path" }

G = pick([IOError, 1])
G2 = G
t { raise G2, "alias" }

E2 = pick([ArgumentError, 3])
E2 = pick([KeyError, 3])
t { raise E2, "set twice" }
F = [1].empty? ? TypeError : IOError
t { raise F, "conditional" }

class My < StandardError
  def initialize(m = "dflt") = super("my " + m)
end
K = pick([My, 1])
t { raise K }
t { raise K, "arg" }

ERR = pick([RuntimeError.new("instance"), 1])
t { raise ERR }
L = pick(["a string", 1])
t { raise L }
N = pick([5, 1])
t { raise N }
