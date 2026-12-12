# A call on a boxed receiver with a count its class refuses raises CRuby's
# ArgumentError, with that class's range, also where another builtin class
# takes the count: Hash#count takes at most one argument, String#count one or
# more. The check for a boxed receiver gave up as soon as one class took the
# count, and the Hash raised NoMethodError ("undefined method 'count' for an
# instance of Hash"). The receiver of the class that takes the count answers,
# also through a boxed slice of two arguments, whose String, Symbol and Array
# side the dispatch re-enters as `[]`: Hash#[] refuses two, and the check of
# that re-entry read the receiver before it was set.
def try(label)
  r = yield
  p [label, :ran, r]
rescue ArgumentError => e
  p [label, e.class, e.message]
rescue NoMethodError, TypeError => e
  p [label, e.class]
end

x = [{ a: 1 }, "abc", :abc, [1, 2], 65]
h, s, y, a, i = (0...x.size).map { |k| x[k + ARGV.size] }

try(:hash_count2) { h.count(1, 2) }
try(:hash_delete2) { h.delete(:a, 2) }
try(:array_count2) { a.count(1, 2) }
try(:string_count2) { s.count("a", "b") }
try(:string_delete2) { s.delete("a", "b") }
try(:string_chr1) { s.chr(1) }
try(:string_slice3) { s.slice(1, 2, 3) }
try(:symbol_slice0) { y.slice }
try(:int_chr0) { i.chr }
try(:string_slice2) { s.slice(1, 2) }
try(:symbol_slice2) { y.slice(0, 2) }
try(:array_slice2) { a.slice(0, 1) }
try(:hash_slice2) { h.slice(:a, :b) }

x.each do |o|
  try(:count2) { o.count(1, 2) }
  try(:slice2) { o.slice(0, 1) }
end
p h.count, a.count(1), s.chr, y.slice(0), h
