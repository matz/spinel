# A send whose name a variable holds, of a String method that changes its
# receiver, on a receiver written as an assignment in place: the String the
# assignment answers is the one changed.

s = +"hello"
n = :upcase!
(w = s).send(n)
p s

s = +"hello"
n = :sub!
w = nil
(w ||= s).__send__(n, "l", "L")
p s

s = +"hello"
n = "sub!".dup
(w = s).__send__(n, "l", "L")
p s

s = +"hello"
n = :delete!
(w = s).__send__(n, "l")
p s

s = +"hello"
n = :upcase!
(w = s).public_send(n)
p s

s = +"hello"
n = :replace
(w = s).send(n, "bye")
p s

s = +"hello"
n = :<<
(w = s).send(n, "!")
p s

s = +"hello"
n = :upcase
p (w = s).send(n)
p s

t = +"abc"
w = +"zzz"
n = :upcase!
w &&= t
w.send(n)
(w &&= t).send(n)
p t

def subst(o, name) = (w = o; w = nil if ARGV.size > 99; w).__send__(name, "l", "L")
s = +"hello"
subst(s, :sub!)
p s

@iv = nil
s = +"hello"
n = :capitalize!
(@iv = s).send(n)
p s
p @iv
