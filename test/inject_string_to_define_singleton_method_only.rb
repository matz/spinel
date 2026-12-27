# A String handed to a reduce the program makes by define_singleton_method alone stays a String.
o = Object.new
o.define_singleton_method(:reduce) { |x| x }
p o.reduce("max")
p [1, 2].inject("+"), [12, 18].reduce("gcd")
