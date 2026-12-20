# A method whose value is a yield under a condition, called with blocks
# that answer values of different kinds: each call answers its own
# block's value.

def t = (yield if ARGV.empty?)
p t { 2 }
p t { 1.5 }
p t { "s" }

def u = (ARGV.empty? ? yield : nil)
p u { 3 }
p u { 2.5 }

def v
  unless ARGV.size > 0
    yield 4
  end
end
p v { |x| x * 2 }
p v { |x| x / 8.0 }
p v { |x| [x] }

def w
  case ARGV.size
  when 0 then yield
  else :none
  end
end
p w { 1 }
p w { :sym }

def same = (yield if ARGV.empty?)
p same { 5 } + 1
