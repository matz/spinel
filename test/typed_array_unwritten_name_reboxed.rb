# a call on a typed Array that no typed row writes, of a name Array has
# (initialize_copy through send, given an object whose to_ary answers an
# Array): taken by the boxed dispatch's builtin arm, not CRuby's
# NoMethodError
def t
  p yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
class WA
  (def to_ary() = "x\0y".b) if ARGV.size > 99
  def to_ary = [7, 8]
end
ta = [3]
t { ta.send(:initialize_copy, WA.new); ta }
