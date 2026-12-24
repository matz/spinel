cs = [Integer, Object, String, Symbol]
p cs.map { |c| c.respond_to?(:new) }
p cs.map { |c| c.respond_to?(:new, true) }
p cs.map { |c| c.respond_to?(:allocate, true) }
