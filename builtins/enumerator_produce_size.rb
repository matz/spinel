# The size: of Enumerator.produce written as a value the compiler cannot read
# (`size: n`), spliced by the parser for a program that calls produce with a
# size:, and reached through the analysis' lowering of produce
# (desugar_enumerator_produce_at), which hands it the value. CRuby keeps nil,
# a callable and Float::INFINITY as they are, and converts any other value
# with to_int, a TypeError where it has none.
def __sp_produce_size(v)
  return v if v.nil? || v.respond_to?(:call) || (v.is_a?(Float) && v.infinite? == 1)
  raise TypeError, "no implicit conversion of #{v.nil? ? "nil" : v.class} into Integer" unless v.respond_to?(:to_int)
  v.to_int
end
