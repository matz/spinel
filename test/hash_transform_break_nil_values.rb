# transform_keys / transform_values whose block may break keep the nil
# values of the Hash they build, as the same call without the break does.
source = { "a" => 1, "bb" => 2 }.transform_values { |v| v == 1 ? nil : v }
p source.transform_keys { |key| break 0 if ARGV.size > 99; key.length }
p source.transform_keys { |key| break 0 if ARGV.size > 99; key.upcase }

ints = { 1 => 10, 2 => 20 }
p ints.transform_values { |v| break 0 if ARGV.size > 99; v == 10 ? nil : v + 1 }
p ints.transform_keys { |k| break :none if k > 5; k * 2 }
p ints.transform_keys { |k| break :none if k > 1; k * 2 }
