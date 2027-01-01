# instance_eval supplies the receiver after the parser has scanned the names.
h = {a: 1, b: 2}
p h.instance_eval { each.map { |k, v| h[:b] = 4 if k == :a; v } }
