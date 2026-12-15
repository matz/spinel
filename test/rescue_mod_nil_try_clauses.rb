# A rescue modifier whose try answers nil on some path joins the fallback's
# type with nil: through a begin's body, rescues and else (never its ensure),
# and through a `then` that answers its block's nil.

def nothing = nil
def boom = raise("x")
def three = 3

a = (begin
  nothing
ensure
  puts "ensured"
end) rescue (1..3)
p a

b = (begin; boom; rescue; nil; end) rescue (1..3)
p b

c = (begin; nothing; rescue ArgumentError; 4; else; nil; end) rescue (1..3)
p c

d = (begin; three; ensure; nothing; end) rescue (1..3)
p d

e = (begin; boom; ensure; puts "e"; end) rescue (1..3)
p e

f = (begin; nothing; rescue; raise; end) rescue (1..3)
p f

g = 1.then { nil } rescue (1..3)
p g

h = (begin
  1.then { nil }
ensure
  puts "ensured"
end) rescue (1..3)
p h

# a String or object fallback beside a begin with clauses that answers nil
class Fallback; end
def str_try(c) = (begin; nothing if c; ensure; 0; end) rescue "fallback"
p str_try(true), str_try(false)
def obj_try(c) = (begin; raise "a" if c; rescue; nil; end) rescue Fallback.new
p obj_try(true).nil?, obj_try(false).nil?
s = (begin; 5.then { nil }; ensure; 0; end) rescue "s"
p s

# a then block's Array keeps its elements' nil
def maybe_s(c) = c ? nil : "ok"
pair = 1.then { [maybe_s(true), maybe_s(false)] }
pair.each do |v|
  begin
    p v.size
  rescue NoMethodError => err
    p err.message
  end
end
