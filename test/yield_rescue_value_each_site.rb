# A method that yields under a rescue is compiled at each call site; a yield there has the value of that site's block.
def t
  yield
rescue NoMethodError
  ->{ 4 }.call
end
p t { nil.foo }
x = t { raise NoMethodError, "abcd" }
p x

# a method of its own: more sites at t would change the yield's type
def u
  yield
rescue NoMethodError
  ->{ 4 }.call
end
p u { nil.foo }
p u { next 7 if ARGV.empty?; nil.foo }

def i
  yield
rescue ArgumentError
  2
end
def o
  i { yield }
rescue NoMethodError => e
  e.message.size > 3 ? 1 : "x"
end
p o { nil.foo }
p o { raise ArgumentError, "abcd" }

# a begin around the inner yield: the value of the site whose block has one
def in_begin
  yield
rescue ArgumentError
  "two"
end

def through_begin
  in_begin { begin; yield; end }
rescue StandardError
  "six"
end
p through_begin { nil.foo }
p through_begin { "ok" }
