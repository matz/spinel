# Proc#<< and Proc#>> with an operand written as parentheses holding
# statements: the composed Proc carries a String argument as a String.
up = proc { |s| s.upcase }
su = proc { |s| s.succ }
p ((0; su) << up).call("Ruby")
p((((0; su) >> up).call("Ruby") rescue $!.message))
p (su << (0; up)).call("abc")
p ((0; up) >> (nil; su)).call("xyz")
rv = lambda { |s| s.reverse }
p ((x = rv) << up).call("ruby")
p ((rv; rv) >> up >> su).call("az")
twice = proc { |s| s * 2 }
p ((0; twice) << (0; su)).call("a")
