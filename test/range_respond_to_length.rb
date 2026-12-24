r = (1..3)
p r.respond_to?(:length), r.respond_to?(:size), r.respond_to?(:count)
x = [1, (1..3), "s"].map { |v| v.respond_to?(:length) }
p x
p (1..3).respond_to?(:length)
