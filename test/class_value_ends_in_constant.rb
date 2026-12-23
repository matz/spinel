# A class or module definition whose body ends in a constant's write answers
# that constant's value, also as the last statement of a proc's or a lambda's
# body, where CRuby allows a class definition.

pr = proc { class InProc; X = 1; end }
p pr.call
p InProc::X

l = -> { class InLambda; Y = :y; end }
p l.call

pn = Proc.new { module InModule; Z = [1, 2]; end }
p pn.call
p InModule::Z

module Outer; end
nested = -> { class Outer::Inner; W = "w"; end }
p nested.call
p Outer::Inner::W

v = class Plain; A = 3; B = A + 1; end
p v

w = (module Mod; C = 5.5; end)
p w

u = if ARGV.empty? then class Branch; D = 6; end end
p u

p [1].map { class Each; E = 7; end }

def run(f) = f.call
p run(-> { class Arg; F = 8; end })
