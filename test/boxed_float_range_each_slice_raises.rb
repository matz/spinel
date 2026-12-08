# A blockless each_slice or each_cons on a boxed Float Range is CRuby's
# "can't iterate from Float" (NilClass for a beginless one), where listing
# its members raised NoMethodError naming Range.
def any(x) = x

def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

any(1..2)
t { any(1.0..2.0).each_slice(2).first(2) }
t { any(1.5..).each_cons(2).first(1) }
t { any(..2.5).each_slice(2).first(1) }
t { any(1..4).each_slice(2).first(2) }
t { any(1..4).each_cons(3).to_a }
