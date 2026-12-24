class K2 < KeyError; def key = :own; end
begin; raise K2.new("m", receiver: {}, key: :zz); rescue KeyError => e; p [e.class, e.key]; end
