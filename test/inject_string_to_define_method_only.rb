# A String handed to an inject the program makes by define_method alone stays a String.
class C
  define_method(:inject) { |x| x }
end
p C.new.inject("+")
p [1, 2].inject("+"), [12, 18].reduce("gcd")
