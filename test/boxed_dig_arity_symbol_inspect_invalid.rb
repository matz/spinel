# dig with no key on a Struct, an Array or a Hash read out of a container
# was NoMethodError for want of a zero-argument arm; CRuby's ArgumentError.
# Symbol#inspect of a name with bytes that are no UTF-8 (a binary String's
# Symbol) printed the bytes bare; CRuby quotes and spells them. And
# String#to_sym of a UTF-8 String with such bytes is CRuby's EncodingError.
def t; yield; rescue Exception => e; "#{e.class}: #{e.message[0, 60]}"; end
K = Struct.new(:a)
i = K.new(K.new({ b: [1] }))
j = [i, 1].first
p t { j.dig }, t { j.dig(:a, :a, :b, 0) }, t { [[1], 1].first.dig }, t { [{ a: 1 }, 1].first.dig }, t { [{ a: 1 }, 1].first.dig(:a) }
@k = Struct.new(:a)
@i = @k.new(@k.new({ b: [1, 2, 3] }))
p t { @i.dig }, t { @i.dig(:a, :a, :b, 2) }
p "foo\xA4".b.to_sym.inspect, "\xff".b.to_sym.inspect, "ok".b.to_sym.inspect, "a\xA4 b".b.to_sym.inspect, "\xE3\x81".b.to_sym.inspect
p "café".to_sym.inspect, :"café".inspect, "a b".b.to_sym.inspect
p t { "caf\xC3".to_sym }, t { "caf\xC3".intern }, t { ["caf\xC3", 1].first.to_sym }, t { "caf\xC3".b.to_sym.inspect }
p "foo\xA4".b.to_sym.to_s.bytes, "foo\xA4".b.to_sym.size, "foo\xA4".b.to_sym == "foo\xA4".b.to_sym
