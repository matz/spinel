# A program's own respond_to? in NilClass builds beside a String that may be nil.
class NilClass
  def respond_to?(n, all = false) = :rt
end

def f(x) = x ? "a" : nil

p f(true).respond_to?(:upcase)
p nil.respond_to?(:upcase)
s = f(false)
p s.respond_to?(:upcase)
