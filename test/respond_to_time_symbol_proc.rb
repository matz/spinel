# Typed Time, Symbol, and Proc respond_to? read CRuby's generated core table
# rather than stale hand-written arrays.

t = Time.at(0)
p t.respond_to?(:utc_offset)
p t.respond_to?(:gmt_offset)
p t.respond_to?(:gmtoff)
p t.respond_to?(:getgm)
p t.respond_to?(:ceil)
p t.respond_to?(:floor)
p t.respond_to?(:round)
p t.respond_to?(:deconstruct_keys)
p t.respond_to?(:xmlschema)
p t.respond_to?(:iso8601)
p t.respond_to?(:to_time)
p t.respond_to?(:_dump)
p t.respond_to?(:_dump, true)
p t.respond_to?(:no_such_time_method)

s = :hello
p s.respond_to?(:intern)
p s.respond_to?(:casecmp)
p s.respond_to?(:casecmp?)
p s.respond_to?(:match?)
p s.respond_to?(:slice)
p s.respond_to?(:no_such_sym_method)

pr = proc { |x| x }
p pr.respond_to?(:source_location)
p pr.respond_to?(:binding)
p pr.respond_to?(:"()")
p pr.respond_to?(:no_such_proc_method)

# Live undef_method on Symbol still turns respond_to? false.
class Symbol
  undef_method :casecmp
end
p s.respond_to?(:casecmp)
