# A method whose value is a conditional with a yield arm, called with
# blocks of different kinds, answers each block's value.
def t = (yield if ARGV.empty?)
p t { 2 }
p t { 1.5 }

def v
  ARGV.empty? ? yield : nil
end
p v { 2 }
p v { "s" }

def w
  yield if ARGV.empty?
end
p w { 2 }
p w { :sym }
