# A class or module value's equal?, == and != against a value the compiler
# does not narrow (an element of a mixed Array, a parameter) compare
# identities, as against another class value: a class is one object per
# name. `UNSET = Module.new.freeze; UNSET.equal?(row[i])`, a library's
# sentinel in a lazily built attribute row, is true for the sentinel alone
# and false for every other value, nil among them.
class Row
  UNSET = Module.new.freeze
  def initialize(row) = @row = row
  def key_at?(index) = index < @row.size && !UNSET.equal?(@row[index])
  def values = @row.reject { |v| UNSET.equal?(v) }
  def unset_count = @row.count { |v| UNSET == v }
  def set_count = @row.count { |v| UNSET != v }
  def row_count(k) = @row.count { |v| k.equal?(v) }
end
class Other; end
r = Row.new([1, Row::UNSET, "x", nil, 2.5, Other, Row::UNSET, :s, Row])
p r.key_at?(0), r.key_at?(1), r.key_at?(5), r.key_at?(9)
p r.values, r.unset_count, r.set_count, r.row_count(Other), r.row_count(Row)
