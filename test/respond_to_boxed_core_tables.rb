# Boxed Symbol, Proc, Time, and Enumerable respond_to? read tables generated
# from CRuby's core_class_methods.inc rather than stale hand-written arrays.

items = [:hello, proc { |x| x }, Time.at(0), [1, 2]]

s = items[0]
p [s.respond_to?(:<), s.respond_to?(:<=), s.respond_to?(:>), s.respond_to?(:>=),
   s.respond_to?(:between?), s.respond_to?(:encoding), s.respond_to?(:match),
   s.respond_to?(:=~), s.respond_to?(:intern), s.respond_to?(:no_such_sym_method)]

pr = items[1]
p [pr.respond_to?(:call), pr.respond_to?(:binding), pr.respond_to?(:ruby2_keywords),
   pr.respond_to?(:source_location), pr.respond_to?(:"()"), pr.respond_to?(:no_such_proc_method)]

t = items[2]
p [t.respond_to?(:utc_offset), t.respond_to?(:xmlschema), t.respond_to?(:ceil),
   t.respond_to?(:deconstruct_keys), t.respond_to?(:no_such_time_method)]

a = items[3]
p [a.respond_to?(:tally), a.respond_to?(:to_set), a.respond_to?(:chunk_while),
   a.respond_to?(:no_such_enum_method)]
