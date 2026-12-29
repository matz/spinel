# spinel: reject-unsupported: Kernel#Complex of an object whose #to_c is an attribute reader
# ... CRuby calls the reader; the conversion bridge calls only a method of the class's own. An attr_reader of the name
# is a def by then (desugar_protocol_readers); a Struct's member is not.
R = Struct.new(:to_c)


p Complex(R.new(Complex(3, 4)))
