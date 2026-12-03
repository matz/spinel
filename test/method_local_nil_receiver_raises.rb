# A local that may hold a Method or nil: a call on it while it holds nil
# raises NoMethodError for nil, as CRuby's does, and one while it holds the
# Method answers from the Method.
class Voice
  def speak(a) = "d#{a}"
end

def try
  yield
rescue NoMethodError => e
  e.message
end

d = Voice.new
if ARGV.size > 99
  m0 = d.method(:speak)
end
p try { m0.owner }
p try { m0.parameters }
p try { m0.arity }
p try { m0.name }
p try { m0.call(1) }
p try { m0.(1) }
p try { m0[1] }

m1 = ARGV.size > 99 ? nil : d.method(:speak)
p try { m1.owner }, try { m1.call(2) }, try { m1.arity }

m2 = nil
2.times do |i|
  p try { m2.call(i) }
  m2 = d.method(:speak)
end
