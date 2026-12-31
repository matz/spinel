require_relative "datatypes"
require "date"
require "bigdecimal"
require "strscan"
require "stringio"
require "monitor"

class Scanner < StringScanner
end

class Plain
end

[Date.new(2024, 2, 29), DateTime.new(2024, 2, 29), BigDecimal("1.25"),
 StringScanner.new("a"), Scanner.new("b"), StringIO.new("c"), Monitor.new,
 Date::Infinity.new, Plain.new].each do |v|
  p [v.class, CextDataTypes.data?(v)]
end
