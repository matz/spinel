# A run-time visibility edit (public by a name held in a variable) puts a
# check ahead of calls that may reach an edited method. A call the receiver's
# class lacks still raises NoMethodError in a value position.
class Module
  def make_public(name)
    public name
  end
end

def check(msg = nil)
  msg ||= "none"
  msg = msg.call if Proc === msg
  msg
end

p check
p check("a string")
p check(-> { "from a proc" })

def label(msg = nil)
  msg ||= "none"
  msg = msg.call if msg.is_a?(Proc)
  msg.upcase
end

p label
p label(-> { "lazy" })

def bad(s)
  s.call
rescue NoMethodError => e
  e.message
end

p bad("x")
