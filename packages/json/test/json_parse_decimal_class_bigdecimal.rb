# decimal_class: BigDecimal -- each float of the document read by
# Kernel#BigDecimal from its text, exactly, as json's parser does.
require "json"
require "bigdecimal"
a = JSON.parse('[1.1, 0.30000000000000004, -2.5e-3, 1e400, 7, "1.5"]', decimal_class: BigDecimal)
a.each { |v| p [v.class, v.is_a?(BigDecimal) ? v.to_s : v] }
p (a[0] + BigDecimal("2.2")).to_s
h = JSON.parse('{"price": 19.99, "qty": 3}', decimal_class: BigDecimal, symbolize_names: true)
p h[:price].class, (h[:price] * h[:qty]).to_s("F")
