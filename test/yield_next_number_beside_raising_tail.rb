# A block whose `next` carries a number and whose tail raises, at a yield
# another site's block makes boxed.
def ynr_try(label)
  r = yield
  p r
rescue TypeError => e
  p e.message
end
ynr_try("NilClass") { next 7 if ARGV.size > 99; NilClass.allocate }
ynr_try("Integer") { Integer.allocate }
ynr_try("Float") { next 1.5 if ARGV.empty?; Float.allocate }
ynr_try("Int") { next 8 if ARGV.empty?; Integer.allocate }
ynr_try("str") { "s" }
